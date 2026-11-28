#include "Drive4.h"

typedef struct {
    GPIO_TypeDef *port1, *port2;    // 两个方向控制引脚所在端口
    uint16_t pin1, pin2;          // 两个方向控制引脚
    int8_t polarity;          // 方向极性：1 正接，-1 反接
} Wheel;
/* 左前、右前、左后、右后。某轮前进时反转，可将该轮 polarity 改为 -1。 */
static const Wheel wheels[] = {                             //const：只读
    {GPIOB, GPIOB, GPIO_Pin_12, GPIO_Pin_13, 1},
    {GPIOB, GPIOB, GPIO_Pin_14, GPIO_Pin_15, 1},
    {GPIOB, GPIOB, GPIO_Pin_3, GPIO_Pin_4, 1},
    {GPIOB, GPIOA, GPIO_Pin_5, GPIO_Pin_15, 1}
};

/**
  * 函    数：同时设置四轮方向和占空比
  * 参    数：percent 范围 -100～100，负数后退，零待机
  */
void Drive4_Set(int percent)
{
    unsigned i;
    uint16_t duty;
    GPIO_ResetBits(GPIOB, GPIO_Pin_10);
    if (!percent) return;   
    //设置死区	
    if (percent > 100) percent = 100;    
    if (percent < -100) percent = -100;
	
    //设置方向
	for (i = 0; i < 4; ++i) {               
        const Wheel *w = &wheels[i];
        int forward = percent * w->polarity > 0;    //得到电机方向（bool值）
        GPIO_WriteBit(w->port1, w->pin1, forward ? Bit_SET : Bit_RESET);
        GPIO_WriteBit(w->port2, w->pin2, forward ? Bit_RESET : Bit_SET);
    }
	
	//设置占空比
    duty = (uint16_t)((percent > 0 ? percent : -percent) * 36);   
	//初始化pwm满量程为3600，则CCR=percent的绝对值/100*3600
	
	//（占空比=ccr/arr+1）
    TIM3->CCR1 = duty;
    TIM3->CCR2 = duty;
    TIM3->CCR3 = duty;
    TIM3->CCR4 = duty;
	
	//使能驱动（tb6612：stby
    GPIO_SetBits(GPIOB, GPIO_Pin_10);
}

/*函    数：初始化两块 TB6612，TIM3 四路输出 20 kHz PWM，上电待机*/
void Drive4_Init(void)
{
    GPIO_InitTypeDef gpio;
    TIM_OCInitTypeDef oc;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE);
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Pin = GPIO_Pin_3 | GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_10 |
                    GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOB, &gpio);
    gpio.GPIO_Pin = GPIO_Pin_15;
    GPIO_Init(GPIOA, &gpio);
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_Init(GPIOA, &gpio);
    gpio.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1;
    GPIO_Init(GPIOB, &gpio);
    TIM3->ARR = 3599;                        //pwm满量程为3600
    TIM_OCStructInit(&oc);
    oc.TIM_OCMode = TIM_OCMode_PWM1;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OC1Init(TIM3, &oc);
    TIM_OC2Init(TIM3, &oc);
    TIM_OC3Init(TIM3, &oc);
    TIM_OC4Init(TIM3, &oc);
    TIM_Cmd(TIM3, ENABLE);
    Drive4_Set(0);
}

