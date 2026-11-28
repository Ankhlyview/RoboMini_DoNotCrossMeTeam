#ifndef BLUETOOTH_REMOTE_H
#define BLUETOOTH_REMOTE_H

#include <stdint.h>

void BluetoothRemote_Init(void);
void BluetoothRemote_Poll(void);

/* 教程的串口发送接口，使用比赛工程的蓝牙串口 USART2。 */
void Serial_SendByte(uint8_t Byte);
void Serial_SendArray(const uint8_t *Array, uint16_t Length);
void Serial_SendString(const char *String);
void Serial_SendNumber(uint32_t Number, uint8_t Length);
void Serial_Printf(const char *Format, ...);

#endif
