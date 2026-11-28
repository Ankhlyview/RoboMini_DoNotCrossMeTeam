#include "stm32f10x.h"
#include "DebugSerial.h"
#include "Encoder.h"
#include <stdio.h>
#include <string.h>

//电脑串口助手发送 @shouencoder \r\n 后，可收到四个轮子的编码器计数信息

#define DEBUG_BAUD_RATE  9600U   /* 与 USB 串口助手一致，单位为位/秒 */
#define HEX_DATA_SIZE    4U      /* 包头和包尾之间有 4 个原始数据字节 */

/*接收状态机：
状态	    含义
WAIT_HEADER	等待包头（起始字符 / 帧头）
TEXT_DATA	正在接收文本格式的数据
TEXT_LF	 文本帧结束，等待换行 / 结束符（LF）
HEX_DATA	正在接收十六进制数据
HEX_TAIL	十六进制帧的收尾阶段（等待尾字符 / 校验）
*/
typedef enum { WAIT_HEADER, TEXT_DATA, TEXT_LF, HEX_DATA, HEX_TAIL } RxState;
typedef enum { NO_PACKET, TEXT_READY, HEX_READY } PacketType;

static uint8_t RxPacket[100];            /* 中断接收区；文本预留一字节放字符串结束符 */
static volatile PacketType RxFlag;       

/**
  * 函    数：初始化 USB 调试串口 USART1，9600 位/秒、8 位数据、无校验、1 位停止位
  */
void DebugSerial_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef uart;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Pin = GPIO_Pin_9;
    GPIO_Init(GPIOA, &gpio);
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    gpio.GPIO_Pin = GPIO_Pin_10;
    GPIO_Init(GPIOA, &gpio);

    USART_StructInit(&uart);
    uart.USART_BaudRate = DEBUG_BAUD_RATE;
    uart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &uart);
    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
    NVIC_EnableIRQ(USART1_IRQn);
    USART_Cmd(USART1, ENABLE);
}

/* 逐字节收包：文本格式为 @ + 命令 + \r\n；HEX 格式为 FF + 4 字节 + FE。 */
void USART1_IRQHandler(void)
{
    static RxState State = WAIT_HEADER;
    static unsigned Index;
    uint16_t Status = USART1->SR;
    uint8_t Byte;

    if (!(Status & (USART_SR_RXNE | USART_SR_ORE))) return;
    Byte = (uint8_t)USART_ReceiveData(USART1);
    if (Status & (USART_SR_ORE | USART_SR_NE | USART_SR_FE))
    {
        State = WAIT_HEADER;
        return;
    }
    if (RxFlag != NO_PACKET) return;

    switch (State)
    {
        case TEXT_DATA:
            if (Byte == '\r') State = TEXT_LF;
            else if (Byte >= ' ' && Byte <= '~' && Byte != '@' && Index < sizeof(RxPacket) - 1)
                RxPacket[Index++] = Byte;
            else break;                  /* 格式错误，尝试把当前字节当作新包头 */
            return;

        case TEXT_LF:
            if (Byte == '\n')
            {
                RxPacket[Index] = '\0';
                RxFlag = TEXT_READY;
            }
            break;

        case HEX_DATA:
            RxPacket[Index++] = Byte;    /* 包内允许出现 FF、FE 等任意字节 */
            if (Index == HEX_DATA_SIZE) State = HEX_TAIL;
            return;

        case HEX_TAIL:
            if (Byte == 0xFE) RxFlag = HEX_READY;
            break;

        default:
            break;
    }

    Index = 0;
    if (Byte == '@') State = TEXT_DATA;
    else if (Byte == 0xFF) State = HEX_DATA;
    else State = WAIT_HEADER;
}

/* 主循环处理一条调试请求。每次最多发送一个字节，使串口回传期间仍可处理蓝牙。 */
void DebugSerial_Poll(void)
{
    static char Reply[80];              /* 可容纳四个带符号的 32 位编码器计数及分隔符 */
    static unsigned Length, Sent;  //static变量默认初始化为0
	
    if (Sent == Length && RxFlag != NO_PACKET)
    {
        /* 只处理编码器查询指令 ENC，其他指令不再应答 */
        if (strcmp((char *)RxPacket, "@showencoder") == 0)
        {
            sprintf(Reply, "Encoder:%ld,%ld,%ld,%ld\r\n",
                    (long)EncoderDelta[0], (long)EncoderDelta[1],
                    (long)EncoderDelta[2], (long)EncoderDelta[3]);
            Length = strlen(Reply);
		    Sent = 0;
        }

        RxFlag = NO_PACKET;
    }
	
	/* 还有字节要发且发送寄存器空：发一个字节 */
	if (Sent < Length && USART_GetFlagStatus(USART1, USART_FLAG_TXE) == SET)
        USART_SendData(USART1, (uint8_t)Reply[Sent++]);                
}


