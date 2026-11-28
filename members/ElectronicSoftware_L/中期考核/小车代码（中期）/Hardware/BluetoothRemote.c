#include "stm32f10x.h"
#include "BluetoothRemote.h"
#include "Drive4.h"
#include "AngleServo.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/*手机端：左遥杆：-100~100，步长1
          滑杆1：0~180，步长1*/

char Serial_RxPacket[100];
volatile uint8_t Serial_RxFlag;  /* 中断置位，主循环取走完整包后清零 */

/**
  * 函    数：初始化 HC-04 收发串口，配置为 9600 位/秒、8 位数据、1 位停止位、无校验
  * 接    线：HC-04 的 TXD 接 PA3（USART2_RX），RXD 接 PA2（USART2_TX）
  */
void BluetoothRemote_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);

    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    USART_StructInit(&USART_InitStructure);
    USART_InitStructure.USART_BaudRate = 9600;
    USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(USART2, &USART_InitStructure);
    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
    NVIC_EnableIRQ(USART2_IRQn);
    USART_Cmd(USART2, ENABLE);
}

/* 数据从 USART2 发到手机 */
void Serial_SendByte(uint8_t Byte)  //字节
{
	while (USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET);
	USART_SendData(USART2, Byte);
}

void Serial_SendArray(const uint8_t *Array, uint16_t Length)  //数组
{
	uint16_t i;
	for (i = 0; i < Length; i ++)
	{
		Serial_SendByte(Array[i]);
	}
}

void Serial_SendString(const char *String)  //字符串
{
	uint8_t i;
	for (i = 0; String[i] != '\0'; i ++)
	{
		Serial_SendByte(String[i]);
	}
}
uint32_t Serial_Pow(uint32_t X, uint32_t Y)
{
	uint32_t Result = 1;
	while (Y --)
	{
		Result *= X;
	}
	return Result;
}

void Serial_SendNumber(uint32_t Number, uint8_t Length)  //数字
{
	uint8_t i;
	for (i = 0; i < Length; i ++)
	{
		Serial_SendByte(Number / Serial_Pow(10, Length - i - 1) % 10 + '0');
	}
}



/* 让 printf 回显走蓝牙串口。 */
int fputc(int ch, FILE *Stream)
{
    (void)Stream;
    Serial_SendByte((uint8_t)ch);
    return ch;
}

void Serial_Printf(const char *Format, ...)
{
    va_list Args;
    va_start(Args, Format);
    vprintf(Format, Args);
    va_end(Args);
}

/*函    数：串口接收中断。遇到 '[' 开始收包，遇到 ']' 补结束符并置收包标志
  */
void USART2_IRQHandler(void)
{
    static uint8_t RxState, pRxPacket;
    uint16_t Status = USART2->SR;
    uint8_t RxData;

    if (!(Status & (USART_SR_RXNE | USART_SR_ORE))) return;
    RxData = (uint8_t)USART_ReceiveData(USART2);  /* 先读 SR 再读 DR，清除接收标志 */
    if (Status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE))
    {
        RxState = 0;
        return;
    }
    if (Serial_RxFlag) return;
    if (RxData == '[')
    {
        RxState = 1;
        pRxPacket = 0;
    }
    else if (RxState == 1)
    {
        if (RxData == ']')
        {
            RxState = 0;
            Serial_RxPacket[pRxPacket] = '\0';
            Serial_RxFlag = 1;
        }
        else if (pRxPacket < sizeof(Serial_RxPacket) - 1 && RxData >= ' ' && RxData <= '~')
        {
            Serial_RxPacket[pRxPacket++] = (char)RxData;
        }
        else
        {
            RxState = 0;  /* 丢弃超长包或非文本数据，从下一包头重新接收 */
        }
    }
}

/* 角度和轴值最多三位有效数字；转换前检查完整字段，避免 atoi 溢出或误读。 */
static int IsControlInteger(const char *Text)
{
    if (!Text) return 0;
    if (*Text == '-' || *Text == '+') Text++;
    while (*Text == '0' && Text[1] != '\0') Text++;
    size_t Digits = strspn(Text, "0123456789");
    return Digits >= 1 && Digits <= 3 && Text[Digits] == '\0';
}

/* 取出一包后立即释放中断接收区，再解析、驱动和回显。 */
void BluetoothRemote_Poll(void)
{
    char Packet[sizeof(Serial_RxPacket)];
    char *Tag;
    size_t Length;

    if (!Serial_RxFlag) return;
    strcpy(Packet, Serial_RxPacket);
    Serial_RxFlag = 0;
    Length = strlen(Packet);
    if (!Length || Packet[0] == ',' || Packet[Length - 1] == ',' || strstr(Packet, ",,")) return;

    Tag = strtok(Packet, ",");
    if (strcmp(Tag, "key") == 0)
    {
        char *Name = strtok(NULL, ",");
        char *Action = strtok(NULL, ",");
        if (!Name || !Action || strtok(NULL, ",")) return;
        if (strcmp(Name, "1") == 0 && strcmp(Action, "up") == 0)
            printf("key,1,up\r\n");
        else if (strcmp(Name, "2") == 0 && strcmp(Action, "down") == 0)
            printf("key,2,down\r\n");
    }
    else if (strcmp(Tag, "slider") == 0)
    {
        char *Name = strtok(NULL, ",");
        char *Value = strtok(NULL, ",");
        if (!Name || !Value || strtok(NULL, ",")) return;

        if (strcmp(Name, "1") == 0)
        {
            if (!IsControlInteger(Value)) return;
            int IntValue = atoi(Value);
            if (IntValue < 0 || IntValue > (int)ANGLE_SERVO_MAX_DEG) return;
            AngleServo_Set((unsigned)IntValue);  /* 滑杆 1：舵机角度 0～180° */
            printf("slider,1,%d\r\n", IntValue);
        }
        else if (strcmp(Name, "2") == 0)
        {
            float FloatValue = (float)atof(Value);  /* 预留浮点滑杆 */
            printf("slider,2,%f\r\n", FloatValue);
        }
    }
    else if (strcmp(Tag, "joystick") == 0)
    {
        char *LeftH = strtok(NULL, ",");
        char *LeftV = strtok(NULL, ",");
        char *RightH = strtok(NULL, ",");
        char *RightV = strtok(NULL, ",");
        if (!IsControlInteger(LeftH) || !IsControlInteger(LeftV) ||
            !IsControlInteger(RightH) || !IsControlInteger(RightV) || strtok(NULL, ",")) return;

        int LH = atoi(LeftH), LV = atoi(LeftV);
        int RH = atoi(RightH), RV = atoi(RightV);
        if (LH < -100 || LH > 100 || LV < -100 || LV > 100 ||
            RH < -100 || RH > 100 || RV < -100 || RV > 100) return;

        Drive4_Set(LV);  /* 左摇杆纵轴：正数前进，负数后退，零停车 */
        printf("joystick,%d,%d,%d,%d\r\n", LH, LV, RH, RV);
    }
}
