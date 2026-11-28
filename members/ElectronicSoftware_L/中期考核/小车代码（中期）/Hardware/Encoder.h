#ifndef ENCODER_H
#define ENCODER_H
#include "stm32f10x.h"
extern volatile int32_t EncoderDelta[4];
void Encoder_Init(void);
void Encoder_Sample(void);
#endif
