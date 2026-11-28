#ifndef ANGLE_SERVO_H
#define ANGLE_SERVO_H
#include "stm32f10x.h"
#define ANGLE_SERVO_MAX_DEG 180U  /* 滑杆 1 可设置的最大指令角度，单位为度 */

void AngleServo_Init(void);
void AngleServo_Set(unsigned degrees);
#endif
