#ifndef WINCH_SERVO_H
#define WINCH_SERVO_H

#include <stdint.h>

#define WINCH_MAX_TENTHS 120   //12 圈，以 0.1 圈为单位

void WinchServo_Init(void);
void WinchServo_SetTarget(uint8_t Tenths);
uint8_t WinchServo_Update(void);

#endif
