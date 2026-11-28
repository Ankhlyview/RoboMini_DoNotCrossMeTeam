#ifndef PLATFORM_SERVO_H
#define PLATFORM_SERVO_H

#include <stdint.h>

void PlatformServo_Init(void);
void PlatformServo_Level(int16_t PitchTenths);

#endif
