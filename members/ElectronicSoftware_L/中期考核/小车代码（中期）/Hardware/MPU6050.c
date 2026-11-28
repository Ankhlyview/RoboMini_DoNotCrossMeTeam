#include "stm32f10x.h"
#include "MPU6050.h"
#include "Delay.h"
#include <math.h>

/* 软件 I2C：PB10 接 SCL，PB11 接 SDA，两线均上拉到 3.3V。 */
#define SCL GPIO_Pin_10
#define SDA GPIO_Pin_11
#define MPU_WRITE 0xD0       //AD0 接地，7 位地址 0x68
#define PITCH_USE_Y 0        //沿 X 箭头测量；若 Y 箭头沿梯子方向，改为 1
#define PITCH_SIGN  1        //安装方向相反时改为 -1

static void BusPin(uint16_t Pin, uint8_t High)
{
	GPIO_WriteBit(GPIOB, Pin, High ? Bit_SET : Bit_RESET);
	Delay_us(5);
}

static void Start(void)
{
	BusPin(SDA, 1);
	BusPin(SCL, 1);
	BusPin(SDA, 0);
	BusPin(SCL, 0);
}

static void Stop(void)
{
	BusPin(SDA, 0);
	BusPin(SCL, 1);
	BusPin(SDA, 1);
}

/* 发送一字节，第九个时钟释放 SDA，让 MPU 回应。 */
static uint8_t Send(uint8_t Byte)
{
	uint8_t i, Ack;
	for (i = 0; i < 8; i ++)
	{
		BusPin(SDA, Byte & 0x80);
		BusPin(SCL, 1);
		BusPin(SCL, 0);
		Byte <<= 1;
	}
	BusPin(SDA, 1);
	BusPin(SCL, 1);
	Ack = GPIO_ReadInputDataBit(GPIOB, SDA) == 0;
	BusPin(SCL, 0);
	return Ack;
}

static uint8_t Receive(uint8_t Last)
{
	uint8_t i, Byte = 0;
	BusPin(SDA, 1);
	for (i = 0; i < 8; i ++)
	{
		BusPin(SCL, 1);
		Byte = (Byte << 1) | GPIO_ReadInputDataBit(GPIOB, SDA);
		BusPin(SCL, 0);
	}
	BusPin(SDA, Last);   //最后一个字节返回 NACK
	BusPin(SCL, 1);
	BusPin(SCL, 0);
	return Byte;
}

static uint8_t WriteReg(uint8_t Reg, uint8_t Value)
{
	uint8_t Ok;
	Start();
	Ok = Send(MPU_WRITE) && Send(Reg) && Send(Value);
	Stop();
	return Ok;
}

static uint8_t ReadRegs(uint8_t Reg, uint8_t *Data, uint8_t Count)
{
	uint8_t i, Ok;
	Start();
	Ok = Send(MPU_WRITE) && Send(Reg);
	if (Ok)
	{
		Start();
		Ok = Send(MPU_WRITE | 1);
	}
	if (Ok)
	{
		for (i = 0; i < Count; i ++)
			Data[i] = Receive(i == Count - 1);
	}
	Stop();
	return Ok;
}

void MPU6050_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	GPIO_SetBits(GPIOB, SCL | SDA);
	GPIO_InitStructure.GPIO_Pin = SCL | SDA;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
}

/* 返回 1 时 Tenths 为上下倾角，单位 0.1 度；返回 0 时显示无数据。 */
uint8_t MPU6050_ReadPitch(int16_t *Tenths)
{
	static uint8_t Ready;
	uint8_t Data[6];
	float X, Y, Z, Pitch;
	if (!Ready)
	{
		Ready = ReadRegs(0x75, Data, 1) && Data[0] == 0x68 &&
		        WriteReg(0x6B, 0x01) && WriteReg(0x1C, 0) && WriteReg(0x1A, 0x04);
		return 0;       //等待下一次刷新，让唤醒和滤波生效
	}
	if (!ReadRegs(0x3B, Data, 6))
	{
		Ready = 0;
		return 0;
	}
	X = (int16_t)((Data[0] << 8) | Data[1]);
	Y = (int16_t)((Data[2] << 8) | Data[3]);
	Z = (int16_t)((Data[4] << 8) | Data[5]);
	if (X == 0 && Y == 0 && Z == 0)
		return 0;
#if PITCH_USE_Y
	Pitch = atan2f(Y, sqrtf(X * X + Z * Z));
#else
	Pitch = atan2f(X, sqrtf(Y * Y + Z * Z));
#endif
	Pitch *= PITCH_SIGN * 572.9578f;   //弧度换算为十分之一度
	*Tenths = (int16_t)(Pitch + (Pitch >= 0 ? 0.5f : -0.5f));
	return 1;
}
