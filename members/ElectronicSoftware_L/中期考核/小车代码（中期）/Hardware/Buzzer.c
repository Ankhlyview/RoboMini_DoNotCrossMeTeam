#include "stm32f10x.h"
#include "Buzzer.h"

/* 响和停各占 5 个 20 ms 周期。低电平驱动有源蜂鸣器。 */
static uint8_t FramesLeft;
static uint8_t BeepsLeft;
static uint8_t Sounding;

void Buzzer_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	GPIO_SetBits(GPIOB, GPIO_Pin_15);
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_15;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
}

/* 新提示覆盖旧提示。若正在响，先留一段间隔，使新提示能听清。 */
void Buzzer_Play(uint8_t Count)
{
	BeepsLeft = Count;
	if (Sounding || Count == 0)
	{
		GPIO_SetBits(GPIOB, GPIO_Pin_15);
		Sounding = 0;
	}
	else
	{
		GPIO_ResetBits(GPIOB, GPIO_Pin_15);
		Sounding = 1;
		BeepsLeft --;
	}
	FramesLeft = 5;
}

void Buzzer_Update(void)
{
	if (FramesLeft == 0 || --FramesLeft != 0)
		return;
	if (Sounding)
	{
		GPIO_SetBits(GPIOB, GPIO_Pin_15);
		Sounding = 0;
		if (BeepsLeft)
			FramesLeft = 5;
	}
	else if (BeepsLeft)
	{
		GPIO_ResetBits(GPIOB, GPIO_Pin_15);
		Sounding = 1;
		BeepsLeft --;
		FramesLeft = 5;
	}
}
