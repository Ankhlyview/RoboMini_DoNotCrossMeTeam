#ifndef MPU6050_H
#define MPU6050_H

#include <stdint.h>

void MPU6050_Init(void);
uint8_t MPU6050_ReadPitch(int16_t *Tenths);

#endif
