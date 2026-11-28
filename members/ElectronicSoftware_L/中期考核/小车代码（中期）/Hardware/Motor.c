#include "stm32f10x.h"
#include "Motor.h"
#include "PWM.h"

/**
  * 函    数：初始化 TB6612FNG 的 A 路，用它控制一台直流电机
  * 参    数：无
  * 返 回 值：无
  */
void Motor_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	/*开启时钟，设置方向引脚和待机引脚*/
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	GPIO_ResetBits(GPIOB, GPIO_Pin_13 | GPIO_Pin_12 | GPIO_Pin_14);
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_13 | GPIO_Pin_12 | GPIO_Pin_14;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/*初始化 PA6 上的 PWM，初始占空比为 0%*/
	PWM_Init();
}

/**
  * 函    数：设置电机的方向和速度
  * 参    数：Speed，范围为 -100 到 100。正数正转，负数反转，0 停止驱动
  * 返 回 值：无
  */
void Motor_SetSpeed(int8_t Speed)
{
	GPIO_ResetBits(GPIOB, GPIO_Pin_14);         //先拉低 STBY，设置方向时暂时关闭驱动
	if (Speed > 0)
	{
		GPIO_SetBits(GPIOB, GPIO_Pin_13);       //AIN1 = 1
		GPIO_ResetBits(GPIOB, GPIO_Pin_12);     //AIN2 = 0，电机正转
		PWM_SetDuty(Speed);
	}
	else if (Speed < 0)
	{
		GPIO_ResetBits(GPIOB, GPIO_Pin_13);     //AIN1 = 0
		GPIO_SetBits(GPIOB, GPIO_Pin_12);       //AIN2 = 1，电机反转
		PWM_SetDuty(-Speed);                    //例如 Speed 为 -30，占空比取 30%
	}
	else
	{
		GPIO_ResetBits(GPIOB, GPIO_Pin_13 | GPIO_Pin_12);
		PWM_SetDuty(0);
		return;                                 //停车时保持 STBY 为低电平
	}
	GPIO_SetBits(GPIOB, GPIO_Pin_14);           //方向和占空比设置好后，使能驱动
}
