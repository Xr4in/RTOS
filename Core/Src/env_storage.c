/* 温湿度记录存储模块 */
#include "env_storage.h"
#include "w25qxx.h"

/*
 * CRC16-Modbus
 *
 * 初始值：0xFFFF
 * 多项式：0xA001
 * 结果低字节在前
 */
uint16_t ENV_Storage_CRC16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;
    uint16_t i;
    uint8_t j;

    if (data == 0)
    {
        return 0U;
    }

    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];

        for (j = 0U; j < 8U; j++)
        {
            if ((crc & 0x0001U) != 0U)
            {
                crc = (crc >> 1U) ^ 0xA001U;
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return crc;
}

/*
 * 将温湿度记录编码为固定16字节
 * 所有多字节字段均采用小端格式
 */
uint8_t ENV_Storage_EncodeRecord(
    const ENV_Record_t *record,
    uint8_t buffer[ENV_STORAGE_RECORD_SIZE])
{
    uint16_t crc;

    if ((record == 0) || (buffer == 0))
    {
        return 0U;
    }

    /* 序号 */
    buffer[0] = (uint8_t)(record->sequence);
    buffer[1] = (uint8_t)(record->sequence >> 8);
    buffer[2] = (uint8_t)(record->sequence >> 16);
    buffer[3] = (uint8_t)(record->sequence >> 24);

    /* 时间戳 */
    buffer[4] = (uint8_t)(record->timestamp);
    buffer[5] = (uint8_t)(record->timestamp >> 8);
    buffer[6] = (uint8_t)(record->timestamp >> 16);
    buffer[7] = (uint8_t)(record->timestamp >> 24);

    /* 温度：int16_t */
    buffer[8] = (uint8_t)((uint16_t)record->temperature);
    buffer[9] = (uint8_t)((uint16_t)record->temperature >> 8);

    /* 湿度：uint16_t */
    buffer[10] = (uint8_t)(record->humidity);
    buffer[11] = (uint8_t)(record->humidity >> 8);

    /* 标志位和保留字段 */
    buffer[12] = record->flags;
    buffer[13] = record->reserved;

    /* CRC只计算前14字节 */
    crc = ENV_Storage_CRC16(buffer, 14U);

    buffer[14] = (uint8_t)(crc);
    buffer[15] = (uint8_t)(crc >> 8);

    return 1U;
}

/*
 * 将16字节解码为温湿度记录
 * CRC正确且数据有效标志置位时返回1
 */
uint8_t ENV_Storage_DecodeRecord(
    const uint8_t buffer[ENV_STORAGE_RECORD_SIZE],
    ENV_Record_t *record)
{
    uint16_t crc_calculated;
    uint16_t crc_stored;

    if ((buffer == 0) || (record == 0))
    {
        return 0U;
    }

    /* 计算CRC */
    crc_calculated = ENV_Storage_CRC16(buffer, 14U);

    crc_stored = (uint16_t)buffer[14];
    crc_stored |= ((uint16_t)buffer[15] << 8);

    if (crc_calculated != crc_stored)
    {
        return 0U;
    }

    /* 序号 */
    record->sequence =
        (uint32_t)buffer[0] |
        ((uint32_t)buffer[1] << 8) |
        ((uint32_t)buffer[2] << 16) |
        ((uint32_t)buffer[3] << 24);

    /* 时间戳 */
    record->timestamp =
        (uint32_t)buffer[4] |
        ((uint32_t)buffer[5] << 8) |
        ((uint32_t)buffer[6] << 16) |
        ((uint32_t)buffer[7] << 24);

    /* 温度 */
    record->temperature = (int16_t)(
        (uint16_t)buffer[8] |
        ((uint16_t)buffer[9] << 8));

    /* 湿度 */
    record->humidity =
        (uint16_t)buffer[10] |
        ((uint16_t)buffer[11] << 8);

    /* 标志位和保留字段 */
    record->flags = buffer[12];
    record->reserved = buffer[13];

    /* 检查记录是否有效 */
    if ((record->flags & ENV_RECORD_FLAG_DATA_VALID) == 0U)
    {
        return 0U;
    }

    return 1U;
}


/*
 * 检查记录地址是否合法：
 * 1. 必须位于历史数据区
 * 2. 必须16字节对齐
 * 3. 必须避开每个扇区前16字节的头部
 * 4. 记录不能跨越扇区
 */
static uint8_t ENV_Storage_CheckRecordAddress(uint32_t address)
{
    uint32_t offset_in_sector;

    if (address < ENV_STORAGE_HISTORY_START)
    {
        return 0U;
    }

    if ((address + ENV_STORAGE_RECORD_SIZE) > ENV_STORAGE_HISTORY_END)
    {
        return 0U;
    }

    if ((address % ENV_STORAGE_RECORD_SIZE) != 0U)
    {
        return 0U;
    }

    offset_in_sector =
        (address - ENV_STORAGE_HISTORY_START) %
        ENV_FLASH_SECTOR_SIZE;

    if (offset_in_sector < ENV_STORAGE_SECTOR_HEADER_SIZE)
    {
        return 0U;
    }

    if ((offset_in_sector + ENV_STORAGE_RECORD_SIZE) >
        ENV_FLASH_SECTOR_SIZE)
    {
        return 0U;
    }

    return 1U;
}

/* 写入一条16字节历史记录 */
uint8_t ENV_Storage_WriteRecord(
    uint32_t address,
    const ENV_Record_t *record)
{
    uint8_t buffer[ENV_STORAGE_RECORD_SIZE];

    if (record == 0)
    {
        return 0U;
    }

    if (ENV_Storage_CheckRecordAddress(address) == 0U)
    {
        return 0U;
    }

    if (ENV_Storage_EncodeRecord(record, buffer) == 0U)
    {
        return 0U;
    }

    if (W25Q64_PageProgram(
            address,
            buffer,
            ENV_STORAGE_RECORD_SIZE) != HAL_OK)
    {
        return 0U;
    }

    return 1U;
}

/* 读取并校验一条16字节历史记录 */
uint8_t ENV_Storage_ReadRecord(
    uint32_t address,
    ENV_Record_t *record)
{
    uint8_t buffer[ENV_STORAGE_RECORD_SIZE];

    if (record == 0)
    {
        return 0U;
    }

    if (ENV_Storage_CheckRecordAddress(address) == 0U)
    {
        return 0U;
    }

    if (W25Q64_ReadData(
            address,
            buffer,
            ENV_STORAGE_RECORD_SIZE) != HAL_OK)
    {
        return 0U;
    }

    return ENV_Storage_DecodeRecord(buffer, record);
}
