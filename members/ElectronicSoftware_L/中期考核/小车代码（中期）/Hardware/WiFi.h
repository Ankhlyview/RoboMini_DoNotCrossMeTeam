#ifndef WIFI_H
#define WIFI_H

/* 主循环用这三个名字区分停车、前进和后退。 */
typedef enum
{
    WIFI_STOP = 0,
    WIFI_FORWARD,
    WIFI_REVERSE
} WiFi_DriveCommand;

void WiFi_Init(void);                         /* 上电时调用一次，准备接收蓝牙数据。 */
WiFi_DriveCommand WiFi_GetDriveCommand(void); /* 读取最近的行驶指令，上电时默认为停车。 */

#endif
