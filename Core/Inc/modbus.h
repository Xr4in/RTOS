
#ifndef __MODBUS_H__
#define __MODBUS_H__

#include "main.h"

/* Modbus RTU 操作结果 */
typedef enum
{
    MODBUS_OK = 0,              /* 读取成功 */
    MODBUS_ERROR_PARAM,         /* 参数错误 */
    MODBUS_ERROR_SEND,          /* RS485 发送失败 */
    MODBUS_ERROR_RECEIVE,       /* RS485 接收失败 */
    MODBUS_ERROR_TIMEOUT,       /* 接收超时 */
    MODBUS_ERROR_ADDRESS,       /* 从站地址不匹配 */
    MODBUS_ERROR_FUNCTION,      /* 功能码不匹配 */
    MODBUS_ERROR_LENGTH,        /* 数据长度不匹配 */
    MODBUS_ERROR_CRC            /* CRC 校验失败 */
} Modbus_Status;

/* Modbus RTU CRC16 */
uint16_t Modbus_CRC16(const uint8_t *data, uint16_t length);

/*
 * 读取温湿度传感器
 *
 * slave_addr: 从站地址，默认 0x01
 * temperature_x10: 温度输出，单位 0.1℃
 * humidity_x10: 湿度输出，单位 0.1%
 *
 * 返回值：Modbus_Status
 */
Modbus_Status Modbus_ReadTemperatureHumidity(
    uint8_t slave_addr,
    int16_t *temperature_x10,
    uint16_t *humidity_x10
);

#endif
