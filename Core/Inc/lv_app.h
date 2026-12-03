
#ifndef __LV_APP_H
#define __LV_APP_H

#include "lvgl.h"
#include <stdint.h>

/* 初始化网关主界面 */
void LV_App_Init(void);

/* 更新温度，参数单位为 0.1℃，例如 256 表示 25.6℃ */
void LV_App_SetTemperature(int16_t temperature_x10);

/* 更新湿度，参数单位为 0.1%，例如 623 表示 62.3% */
void LV_App_SetHumidity(uint16_t humidity_x10);

/* 更新 Wi-Fi 状态：1 已连接，0 未连接 */
void LV_App_SetWifiStatus(uint8_t connected);

/* 更新 MQTT 状态：1 已连接，0 未连接 */
void LV_App_SetMqttStatus(uint8_t connected);

/* 更新 RS485 状态：1 通信正常，0 通信异常 */
void LV_App_SetRS485Status(uint8_t connected);

#endif
