#include "stm32f10x.h"
#include "WiFi.h"
#include "LadderServo.h"
#include "WinchServo.h"
#include <string.h>

static volatile WiFi_DriveCommand DriveCommand = WIFI_STOP;  //中断更新，主循环读取
/* 串口诊断：保留最近 32 个原始字节，包括不符合按键格式的数据。 */
static volatile uint8_t WiFi_RawBytes[32];
static volatile uint32_t WiFi_RxCount;
static volatile uint32_t WiFi_ErrorCount;

/**
  * 函    数：初始化 HC-04 蓝牙串口，PA9 接模块 RXD，PA10 接模块 TXD
  */
void WiFi_Init(void)
{
	/*开启时钟*/
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);	//开启USART1的时钟
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);	//开启GPIOA的时钟
	
	/*GPIO初始化*/
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);					//将PA9引脚初始化为复用推挽输出
	
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);					//将PA10引脚初始化为上拉输入
	
	/*USART初始化*/
	USART_InitTypeDef USART_InitStructure;					//定义结构体变量
	USART_InitStructure.USART_BaudRate = 9600;				//波特率
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;	//硬件流控制，不需要
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;	//模式，发送模式和接收模式均选择
	USART_InitStructure.USART_Parity = USART_Parity_No;		//奇偶校验，不需要
	USART_InitStructure.USART_StopBits = USART_StopBits_1;	//停止位，选择1位
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;		//字长，选择8位
	USART_Init(USART1, &USART_InitStructure);				//将结构体变量交给USART_Init，配置USART1
	
	/*中断输出配置*/
	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);			//开启串口接收数据的中断
	
	/*NVIC中断分组*/
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);			//配置NVIC为分组2
	
	/*NVIC配置*/
	NVIC_InitTypeDef NVIC_InitStructure;					//定义结构体变量
	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;		//选择配置NVIC的USART1线
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;			//指定NVIC线路使能
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;		//指定NVIC线路的抢占优先级为1
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;		//指定NVIC线路的响应优先级为1
	NVIC_Init(&NVIC_InitStructure);							//将结构体变量交给NVIC_Init，配置NVIC外设
	
	/*USART使能*/
	USART_Cmd(USART1, ENABLE);								//使能USART1，串口开始运行
}

/**
  * 函    数：读取手机最近一次有效的行驶指令
  * 返 回 值：WIFI_FORWARD 前进，WIFI_REVERSE 后退，WIFI_STOP 停车
  */
WiFi_DriveCommand WiFi_GetDriveCommand(void)
{
	return DriveCommand;
}

/**
  * 函    数：识别车轮按键、梯子按键和滑杆 1
  * 参    数：RxPacket，方括号之间的文字，例如 "key,1,down"
  */
static void WiFi_ReadControl(const char *RxPacket)
{
	if (strcmp(RxPacket, "key,1,down") == 0)       //strcmp 返回 0 表示文字相同
	{
		DriveCommand = WIFI_FORWARD;
	}
	else if (strcmp(RxPacket, "key,2,down") == 0)
	{
		DriveCommand = WIFI_REVERSE;
	}
	else if (strcmp(RxPacket, "key,1,up") == 0 || strcmp(RxPacket, "key,2,up") == 0)
	{
		DriveCommand = WIFI_STOP;                  //松开任一按钮都停车
	}
	else if (strcmp(RxPacket, "key,3,down") == 0)
	{
		LadderServo_SetTargetAngle(LADDER_MAX_ANGLE);
	}
	else if (strcmp(RxPacket, "key,4,down") == 0)
	{
		LadderServo_SetTargetAngle(0);
	}
	else if (strcmp(RxPacket, "key,5,down") == 0)
	{
		WinchServo_SetTarget(WINCH_MAX_TENTHS);
	}
	else if (strcmp(RxPacket, "key,6,down") == 0)
	{
		WinchServo_SetTarget(0);
	}
	else if (strncmp(RxPacket, "slider,2,", 9) == 0)
	{
		/* 允许 3、3.5、3.50 等写法，精度为十分之一圈。 */
		const char *Digit = RxPacket + 9;
		uint16_t Turns = 0;
		if (*Digit < '0' || *Digit > '9')
			return;
		while (*Digit >= '0' && *Digit <= '9')
		{
			Turns = Turns * 10 + (*Digit++ - '0');
			if (Turns > WINCH_MAX_TENTHS / 10)
				return;
		}
		Turns *= 10;
		if (*Digit == '.')
		{
			Digit ++;
			if (*Digit < '0' || *Digit > '9')
				return;
			Turns += *Digit++ - '0';
			while (*Digit == '0')
				Digit ++;
		}
		if (*Digit == '\0' && Turns <= WINCH_MAX_TENTHS)
			WinchServo_SetTarget((uint8_t)Turns);
	}
	else if (strncmp(RxPacket, "slider,1,", 9) == 0)
	{
		/*例如 [slider,1,25]，逐位读取整数角度，跳过无效指令*/
		const char *Digit = RxPacket + 9;
		uint16_t Angle = 0;
		if (*Digit == '\0')
		{
			return;
		}
		while (*Digit != '\0')
		{
			if (*Digit < '0' || *Digit > '9')
			{
				return;
			}
			Angle = Angle * 10 + (*Digit - '0');
			if (Angle > LADDER_MAX_ANGLE)
			{
				return;
			}
			Digit ++;
		}
		LadderServo_SetTargetAngle((uint8_t)Angle);
	}
}

/**
  * 函    数：USART1 接收中断，收到一个字节时由硬件触发
  * 说    明：逐个字符接收 [,,] 这样的文本包，收到右括号后识别按键
  */
void USART1_IRQHandler(void)
{
	static char RxPacket[24];                 //暂存方括号之间的文字
	static uint8_t RxLength = 0;              //已经存入的字符个数
	static uint8_t RxState = 0;               //0 等待左括号，1 正在接收按键包
	uint16_t Status = USART1->SR;             //先读状态，再读数据，以清除接收和错误标志
	char RxData = (char)USART_ReceiveData(USART1);

	if (Status & USART_SR_RXNE)
	{
		WiFi_RawBytes[WiFi_RxCount % 32] = (uint8_t)RxData;
		WiFi_RxCount ++;
	}
	if (Status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE))
	{
		WiFi_ErrorCount ++;
		DriveCommand = WIFI_STOP;             //接收出错时停车，当前包作废
		RxState = 0;
		return;
	}
	if ((Status & USART_SR_RXNE) == 0)
	{
		return;                               //没有新字节
	}

	if (RxData == '[')                        //包头：从第一个位置重新接收
	{
		RxLength = 0;
		RxState = 1;
	}
	else if (RxData == ']')                   //包尾：只处理完整的包
	{
		if (RxState == 1)
		{
			RxPacket[RxLength] = '\0';        //补上字符串结束符，才能比较文字
			WiFi_ReadControl(RxPacket);
		}
		RxState = 0;
	}
	else if (RxState == 1)
	{
		if (RxLength < sizeof(RxPacket) - 1 && RxData != '\0')
		{
			RxPacket[RxLength] = RxData;      //先存入字符，再移动到下一个位置
			RxLength ++;
		}
		else
		{
			RxState = 0;                      //包过长或含结束符，等待下一个左括号
		}
	}
}
