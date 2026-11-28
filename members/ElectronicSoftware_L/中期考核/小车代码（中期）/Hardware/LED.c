#include "stm32f10x.h"
#include "LED.h"

/* PB0 红灯、PB1 绿灯，高电平点亮。一次写入同时切换两盏灯。 */
void LED_SetRunning(uint8_t Running)
{
	if (Running)
		GPIOB->BSRR = GPIO_Pin_0 | ((uint32_t)GPIO_Pin_1 << 16);
	else
		GPIOB->BSRR = GPIO_Pin_1 | ((uint32_t)GPIO_Pin_0 << 16);
}

void LED_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	LED_SetRunning(0);
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
}
