#include "stm32f10x.h"
#include "WinchServo.h"

/* 首次调试先校准停止脉宽，再选低速脉宽，最后分别实测两个方向每圈用时。 */
#define WINCH_STOP_US        1500
#define WINCH_WIND_US        1950   
#define WINCH_UNWIND_US      1050   //收放线速度（占空比）
/* 暂按 24 秒收 11.5 圈、放 12.5 圈估算；更换负载或脉宽后需重新计时。 */
#define WIND_MS_PER_TURN     2087
#define UNWIND_MS_PER_TURN   1920

static volatile uint8_t TargetTenths;

/* PA2 = TIM2_CH3。梯子初始化时已将 TIM2 配成每 20 ms 一帧。 */
void WinchServo_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	TIM_OCStructInit(&TIM_OCInitStructure);
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = WINCH_STOP_US;
	TIM_OC3Init(TIM2, &TIM_OCInitStructure);
	TIM_OC3PreloadConfig(TIM2, TIM_OCPreload_Enable);
}

/* 绝对目标：例如 35 表示距上电起点 3.5 圈。 */
void WinchServo_SetTarget(uint8_t Tenths)
{
	if (Tenths <= WINCH_MAX_TENTHS)
	{
		TargetTenths = Tenths;
	}
}


/* 每 20 ms 调用一次。根据上一条转速指令估算行程，再决定下一帧的方向。 */
uint8_t WinchServo_Update(void)
{
	static float Position;                 //估算的当前位置，单位是圈
	static float PreviousTarget;
	static int8_t Direction;               //1 收线，-1 放线，0 停止
	float Target = TargetTenths / 10.0f;

	if (Direction > 0)
	{
		Position += 20.0f / WIND_MS_PER_TURN;
		if (Position >= PreviousTarget)
			Position = PreviousTarget;
	}
	else if (Direction < 0)
	{
		Position -= 20.0f / UNWIND_MS_PER_TURN;
		if (Position <= PreviousTarget)
			Position = PreviousTarget;
	}

	if (Target > Position)
	{
		Direction = 1;
		TIM_SetCompare3(TIM2, WINCH_WIND_US);
	}
	else if (Target < Position)
	{
		Direction = -1;
		TIM_SetCompare3(TIM2, WINCH_UNWIND_US);
	}
	else
	{
		Direction = 0;
		TIM_SetCompare3(TIM2, WINCH_STOP_US);
	}
	PreviousTarget = Target;
	return Direction != 0;
}
