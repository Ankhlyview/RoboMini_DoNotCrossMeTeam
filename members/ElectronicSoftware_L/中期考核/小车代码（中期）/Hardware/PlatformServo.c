#include "stm32f10x.h"
#include "PlatformServo.h"

#define PLATFORM_DIRECTION     1     //正反转，将 1 改为 -1
#define PLATFORM_CENTER_US     1500  //水平安装时的位置舵机中位
#define PLATFORM_MIN_US        1000
#define PLATFORM_MAX_US        2000
#define PLATFORM_MAX_STEP_US   8     //每 20 ms 最大脉宽变化

static int16_t PulseUs;

/* PA0 接平台位置舵机。沿用梯子舵机已启动的 TIM2，只配置通道 1。 */
void PlatformServo_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	PulseUs = PLATFORM_CENTER_US;
	TIM_OCStructInit(&TIM_OCInitStructure);
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = PulseUs;
	TIM_OC1Init(TIM2, &TIM_OCInitStructure);
	TIM_OC1PreloadConfig(TIM2, TIM_OCPreload_Enable);
}

/* 输入为平台的实测俯仰角（0.1 度）。偏差越大，每次修正越多。 */
void PlatformServo_Level(int16_t PitchTenths)
{
	int16_t Step;
	if (PitchTenths >= -5 && PitchTenths <= 5)
		return;                        //死区设计：避免舵机在水平附近因微小噪声频繁修正，产生抖动或来回摆动
	Step = PitchTenths / 5;      //步长
	if (Step > PLATFORM_MAX_STEP_US)
		Step = PLATFORM_MAX_STEP_US;
	if (Step < -PLATFORM_MAX_STEP_US)
		Step = -PLATFORM_MAX_STEP_US;     //限制单次修正的最大步长，防止一次调整过猛。

	PulseUs -= PLATFORM_DIRECTION * Step;   //调整当前舵机的脉冲宽度以调整角度
	if (PulseUs < PLATFORM_MIN_US)
		PulseUs = PLATFORM_MIN_US;
	if (PulseUs > PLATFORM_MAX_US)
		PulseUs = PLATFORM_MAX_US;     //避免超出机械行程，防止堵转或损坏舵机
	TIM_SetCompare1(TIM2, PulseUs);   //给定时器返回当前脉冲宽度
}
