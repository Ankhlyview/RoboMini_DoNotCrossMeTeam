#include "AngleServo.h"

//以下三个参数按照电机型号规定
#define SERVO_MIN_PULSE_US  1000U  /* 滑杆 0° 对应的高电平时间，取参考程序的低端示例值，单位 µs */
#define SERVO_MAX_PULSE_US  2000U  /* 滑杆 180° 对应的高电平时间，取参考程序的高端示例值，单位 µs */
#define SERVO_PERIOD_US    20000U  /* 同一舵机相邻两个脉冲的间隔，20 ms 对应 50 Hz */

/**
  * 函    数：设置舵机目标角度
  * 参    数：degrees 为滑杆指令角度（0～180°），实际机械端点需用实物标定
  */
void AngleServo_Set(unsigned degrees)
{
    if (degrees > ANGLE_SERVO_MAX_DEG) degrees = ANGLE_SERVO_MAX_DEG;
    TIM1->CCR1 = SERVO_MIN_PULSE_US + degrees * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US) / ANGLE_SERVO_MAX_DEG;
}

/**
  * 函    数：初始化 PA8 的 50 Hz 舵机信号，上电居中
  */
void AngleServo_Init(void)
{
    GPIO_InitTypeDef gpio;
    TIM_OCInitTypeDef oc;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_TIM1, ENABLE);
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Pin = GPIO_Pin_8;
    GPIO_Init(GPIOA, &gpio);
    TIM1->PSC = 71;  /* TIM1 时钟为 72 MHz，72 分频后每计数一次为 1 µs */
    TIM1->ARR = SERVO_PERIOD_US - 1U;  /* 计数从 0 开始 */
    TIM_OCStructInit(&oc);
    oc.TIM_OCMode = TIM_OCMode_PWM1;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_Pulse = (SERVO_MAX_PULSE_US + SERVO_MIN_PULSE_US) / 2U;  /* 上电输出参考中位 1500 µs */
    TIM_OC1Init(TIM1, &oc);
    TIM_OC1PreloadConfig(TIM1, TIM_OCPreload_Enable);
    TIM_GenerateEvent(TIM1, TIM_EventSource_Update);
    TIM_CtrlPWMOutputs(TIM1, ENABLE);
    TIM_Cmd(TIM1, ENABLE);
}

