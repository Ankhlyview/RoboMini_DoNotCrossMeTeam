#include "Encoder.h"

/* 硬件资源不足，前轮使用硬件编码器完成测速与判向；后轮采用定时中断即A相双边沿中断（测速）+gpio口测B相电平（判向） */
static volatile int32_t RearLeft, RearRight;      //static volatile只在该文件内可用；volatile：管的是编译器对该变量的访问方式（不缓存、每次真实读写

void EXTI4_IRQHandler(void)                    //正交编码计数：测速、判向（正负号）
{
    if (EXTI_GetITStatus(EXTI_Line4) != RESET)
    {
        RearLeft += GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_4) ==
                    GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_5) ? 1 : -1;
        EXTI_ClearITPendingBit(EXTI_Line4);
    }
}

void EXTI9_5_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line8) != RESET)
    {
        RearRight += GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_8) ==
                     GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_9) ? 1 : -1;
        EXTI_ClearITPendingBit(EXTI_Line8);
    }
}

/*函    数：初始化四路编码器
  */
void Encoder_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2 | RCC_APB1Periph_TIM4, ENABLE);
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_4 | GPIO_Pin_5;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    TIM_EncoderInterfaceConfig(TIM2, TIM_EncoderMode_TI12, TIM_ICPolarity_Rising, TIM_ICPolarity_Rising);
    TIM_EncoderInterfaceConfig(TIM4, TIM_EncoderMode_TI12, TIM_ICPolarity_Rising, TIM_ICPolarity_Rising);
    TIM_Cmd(TIM2, ENABLE);
    TIM_Cmd(TIM4, ENABLE);

    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource4);
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource8);
    EXTI_InitStructure.EXTI_Line = EXTI_Line4 | EXTI_Line8;
    EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
    EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    EXTI_InitStructure.EXTI_LineCmd = ENABLE;
    EXTI_Init(&EXTI_InitStructure);
    NVIC_EnableIRQ(EXTI4_IRQn);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
}

/**
  * 函    数：读取约 100 ms 内各轮的编码器计数增量，供 Keil Watch 观察
  * 返 回 值：无，结果按左前、右前、左后、右后写入 EncoderDelta
  */
volatile int32_t EncoderDelta[4];    //本周期脉冲数：测速（正负号判向）
void Encoder_Sample(void)
{
    static uint16_t PreviousFront[2];
    static int32_t PreviousRear[2];
    uint16_t Front[2];
    int32_t Rear[2];
    unsigned i;

    Front[0] = TIM_GetCounter(TIM2);
    Front[1] = TIM_GetCounter(TIM4);
    Rear[0] = RearLeft;
    Rear[1] = RearRight;
    for (i = 0; i < 2; i++)
    {
        EncoderDelta[i] = (int16_t)(Front[i] - PreviousFront[i]);
        EncoderDelta[i + 2] = 2 * (Rear[i] - PreviousRear[i]);        
		/*	前轮：定时器编码器模式统计 A、B 两相各自的上升沿和下降沿 计数4次
			后轮：外部中断只由 A 相的上升沿和下降沿触发，B 相用于判断方向 计数2次*/
        PreviousFront[i] = Front[i];
        PreviousRear[i] = Rear[i];
    }
}
