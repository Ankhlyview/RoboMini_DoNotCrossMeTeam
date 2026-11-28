#ifndef MOTOR_PWM_H
#define MOTOR_PWM_H

#include <stdint.h>

void PWM_Init(void);
void PWM_SetDuty(uint16_t percent);

#endif
