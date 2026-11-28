#include "stm32f10x.h"
#include "Drive4.h"
#include "AngleServo.h"
#include "BluetoothRemote.h"
#include "Encoder.h"
#include "DebugSerial.h"

int main(void)
{
    Drive4_Init();
    Encoder_Init();
    AngleServo_Init();
    BluetoothRemote_Init();
    DebugSerial_Init();

    /* TIM1 每个舵机周期溢出一次，累计五次为 100 ms。 */
    uint8_t Frames = 0;
    while (1)
    {
        BluetoothRemote_Poll();
        DebugSerial_Poll();
        if (TIM_GetFlagStatus(TIM1, TIM_FLAG_Update) == SET)      //用TIM1 更新中断标志做时基（每次计数溢出（更新事件）置位 TIM_FLAG_Update）
        { 
            TIM_ClearFlag(TIM1, TIM_FLAG_Update);
            if (++Frames == 5)     //编码器采样频率 = TIM1 更新频率 / 5
            {
                Frames = 0;
                Encoder_Sample();
            }
        }
    }
}
