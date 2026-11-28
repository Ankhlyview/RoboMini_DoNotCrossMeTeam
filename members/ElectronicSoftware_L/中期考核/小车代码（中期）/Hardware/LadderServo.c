#include "stm32f10x.h"
#include "LadderServo.h"

/* 梯子两端的脉宽（微秒）。先用厂家例程的 1000 微秒作为放下位置。
   举升端暂按原程序的角度比例增加 556 微秒，实际 50 度需装机标定。 */
#define LADDER_LOWERED_PULSE_US  1000
#define LADDER_RAISED_PULSE_US   1556

static volatile uint8_t TargetAngle;    //手机要求的目标角度，初始为 0 度
static uint8_t CurrentAngle;            //当前输出给舵机的指令角度

/**
  * 函    数：初始化抬梯子舵机，信号线接 PA1（TIM2 通道 2）
  */
void LadderServo_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	/*开启时钟，配置舵机信号线*/
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_1;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/*72 MHz 分频到 1 MHz，每计数一次为 1 微秒，每 20 毫秒一个周期*/
	TIM_TimeBaseStructInit(&TIM_TimeBaseInitStructure);
	TIM_TimeBaseInitStructure.TIM_Prescaler = 72 - 1;
	TIM_TimeBaseInitStructure.TIM_Period = 20000 - 1;
	TIM_TimeBaseInit(TIM2, &TIM_TimeBaseInitStructure);

	TIM_OCStructInit(&TIM_OCInitStructure);
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = LADDER_LOWERED_PULSE_US;
	TIM_OC2Init(TIM2, &TIM_OCInitStructure);
	TIM_OC2PreloadConfig(TIM2, TIM_OCPreload_Enable);
	TIM_ClearFlag(TIM2, TIM_FLAG_Update);
	TIM_Cmd(TIM2, ENABLE);
}

/**
  * 函    数：设置梯子的目标角度，范围为 0 到 50 度
  */
void LadderServo_SetTargetAngle(uint8_t Angle)
{
	if (Angle <= LADDER_MAX_ANGLE)
	{
		TargetAngle = Angle;
	}
}

/**
  * 函    数：在主循环中反复调用。每过一个 PWM 周期，朝目标移动 1 度
  * 说    明：定时器负责计时，等待期间主循环仍可处理车轮指令
  */
uint8_t LadderServo_GetTargetAngle(void)
{
	return TargetAngle;
}

/* 本帧有新的角度指令时返回 1。 */
uint8_t LadderServo_Update(void)
{
	uint8_t Angle;
	Angle = TargetAngle;
	if (CurrentAngle < Angle)
	{
		CurrentAngle ++;
	}
	else if (CurrentAngle > Angle)
	{
		CurrentAngle --;
	}
	else
	{
		return 0;
	}
	/* 在放下和举升两个脉宽之间，按当前角度线性换算。 */
	TIM_SetCompare2(TIM2, LADDER_LOWERED_PULSE_US +
		(LADDER_RAISED_PULSE_US - LADDER_LOWERED_PULSE_US) * CurrentAngle / LADDER_MAX_ANGLE);
	return 1;
}
