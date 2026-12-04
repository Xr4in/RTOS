
#include "modbus.h"
#include "rs485.h"

/* Modbus 接收响应长度 */
#define MODBUS_RESPONSE_LENGTH       9U

/* Modbus 通信超时时间 */
#define MODBUS_TX_TIMEOUT             50U
#define MODBUS_RX_TIMEOUT             300U

/**
 * @brief Modbus RTU CRC16 校验
 * @param data 数据指针
 * @param length 数据长度
 * @retval CRC16 计算结果
 *
 * Modbus CRC16:
 * 初始值 0xFFFF
 * 多项式 0xA001
 * 发送时低字节在前，高字节在后
 */
uint16_t Modbus_CRC16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFF;
    uint16_t i;
    uint8_t j;

    if (data == NULL || length == 0U)
    {
        return 0;
    }

    for (i = 0; i < length; i++)
    {
        crc ^= data[i];

        for (j = 0; j < 8U; j++)
        {
            if (crc & 0x0001U)
            {
                crc >>= 1;
                crc ^= 0xA001U;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return crc;
}

/**
 * @brief 读取温湿度传感器
 *
 * 请求：
 * 01 03 00 00 00 02 C4 0B
 *
 * 响应：
 * 01 03 04 HH HH TT TT CRC_L CRC_H
 *
 * 湿度寄存器：0x0000
 * 温度寄存器：0x0001
 */
Modbus_Status Modbus_ReadTemperatureHumidity(
    uint8_t slave_addr,
    int16_t *temperature_x10,
    uint16_t *humidity_x10)
{
    uint8_t request[8];
    uint8_t response[MODBUS_RESPONSE_LENGTH];

    uint16_t crc_received;
    uint16_t crc_calculated;

    uint16_t humidity_raw;
    int16_t temperature_raw;

    HAL_StatusTypeDef hal_status;

    if (temperature_x10 == NULL || humidity_x10 == NULL)
    {
        return MODBUS_ERROR_PARAM;
    }

    /* 构造读取两个保持寄存器的请求 */
    request[0] = slave_addr;
    request[1] = 0x03;
    request[2] = 0x00;
    request[3] = 0x00;
    request[4] = 0x00;
    request[5] = 0x02;

    /* 计算请求 CRC */
    crc_calculated = Modbus_CRC16(request, 6);

    request[6] = (uint8_t)(crc_calculated & 0xFF);
    request[7] = (uint8_t)(crc_calculated >> 8);

    /* 发送请求 */
    hal_status = RS485_Send(
        request,
        sizeof(request),
        MODBUS_TX_TIMEOUT
    );

    if (hal_status != HAL_OK)
    {
        return MODBUS_ERROR_SEND;
    }

    /* 接收传感器响应 */
    hal_status = RS485_Receive(
        response,
        sizeof(response),
        MODBUS_RX_TIMEOUT
    );

    if (hal_status != HAL_OK)
    {
        if (hal_status == HAL_TIMEOUT)
        {
            return MODBUS_ERROR_TIMEOUT;
        }

        return MODBUS_ERROR_RECEIVE;
    }

    /* 检查从站地址 */
    if (response[0] != slave_addr)
    {
        return MODBUS_ERROR_ADDRESS;
    }

    /* 检查功能码 */
    if (response[1] != 0x03)
    {
        return MODBUS_ERROR_FUNCTION;
    }

    /* 检查数据字节数 */
    if (response[2] != 0x04)
    {
        return MODBUS_ERROR_LENGTH;
    }

    /* 提取收到的 CRC，低字节在前 */
    crc_received =
        (uint16_t)response[7] |
        ((uint16_t)response[8] << 8);

    /* 计算响应 CRC */
    crc_calculated = Modbus_CRC16(
        response,
        MODBUS_RESPONSE_LENGTH - 2U
    );

    if (crc_received != crc_calculated)
    {
        return MODBUS_ERROR_CRC;
    }

    /* 湿度寄存器：0x0000 */
    humidity_raw =
        ((uint16_t)response[3] << 8) |
        response[4];

    /* 温度寄存器：0x0001，采用 int16_t 补码 */
    temperature_raw =
        (int16_t)(
            ((uint16_t)response[5] << 8) |
            response[6]
        );

    /* 输出原始倍率为 10 的数据 */
    *humidity_x10 = humidity_raw;
    *temperature_x10 = temperature_raw;

    return MODBUS_OK;
}
