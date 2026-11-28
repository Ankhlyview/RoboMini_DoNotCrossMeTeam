#ifndef LADDER_SERVO_H
#define LADDER_SERVO_H

#include <stdint.h>

#define LADDER_MAX_ANGLE 50

void LadderServo_Init(void);
void LadderServo_SetTargetAngle(uint8_t Angle);
uint8_t LadderServo_Update(void);
uint8_t LadderServo_GetTargetAngle(void);

#endif
