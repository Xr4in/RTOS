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


/* =========================================================
 * 扇区头部编码
 * ========================================================= */

static void ENV_Storage_EncodeSectorHeader(
    uint32_t sector_sequence,
    uint8_t buffer[ENV_STORAGE_SECTOR_HEADER_SIZE])
{
    uint16_t crc;

    /* 固定标识 ENVH */
    buffer[0] = ENV_STORAGE_SECTOR_MAGIC_0;
    buffer[1] = ENV_STORAGE_SECTOR_MAGIC_1;
    buffer[2] = ENV_STORAGE_SECTOR_MAGIC_2;
    buffer[3] = ENV_STORAGE_SECTOR_MAGIC_3;

    /* 扇区序号 */
    buffer[4] = (uint8_t)sector_sequence;
    buffer[5] = (uint8_t)(sector_sequence >> 8);
    buffer[6] = (uint8_t)(sector_sequence >> 16);
    buffer[7] = (uint8_t)(sector_sequence >> 24);

    /* 格式版本 */
    buffer[8] = (uint8_t)ENV_STORAGE_FORMAT_VERSION;
    buffer[9] = 0U;

    /* 单条记录长度 */
    buffer[10] = (uint8_t)ENV_STORAGE_RECORD_SIZE;
    buffer[11] = 0U;

    /* 扇区头部长度 */
    buffer[12] = (uint8_t)ENV_STORAGE_SECTOR_HEADER_SIZE;
    buffer[13] = 0U;

    /* CRC16：只计算前14字节 */
    crc = ENV_Storage_CRC16(buffer, 14U);

    buffer[14] = (uint8_t)crc;
    buffer[15] = (uint8_t)(crc >> 8);
}

/* =========================================================
 * 扇区头部解码和校验
 * ========================================================= */

static uint8_t ENV_Storage_DecodeSectorHeader(
    const uint8_t buffer[ENV_STORAGE_SECTOR_HEADER_SIZE],
    ENV_SectorHeader_t *header)
{
    uint16_t crc_calculated;
    uint16_t crc_stored;

    if ((buffer == 0) || (header == 0))
    {
        return 0U;
    }

    /* 检查固定标识 */
    if ((buffer[0] != ENV_STORAGE_SECTOR_MAGIC_0) ||
        (buffer[1] != ENV_STORAGE_SECTOR_MAGIC_1) ||
        (buffer[2] != ENV_STORAGE_SECTOR_MAGIC_2) ||
        (buffer[3] != ENV_STORAGE_SECTOR_MAGIC_3))
    {
        return 0U;
    }

    /* 检查格式版本 */
    if ((buffer[8] != ENV_STORAGE_FORMAT_VERSION) ||
        (buffer[9] != 0U))
    {
        return 0U;
    }

    /* 检查记录长度 */
    if ((buffer[10] != ENV_STORAGE_RECORD_SIZE) ||
        (buffer[11] != 0U))
    {
        return 0U;
    }

    /* 检查头部长度 */
    if ((buffer[12] != ENV_STORAGE_SECTOR_HEADER_SIZE) ||
        (buffer[13] != 0U))
    {
        return 0U;
    }

    /* 检查CRC */
    crc_calculated = ENV_Storage_CRC16(buffer, 14U);

    crc_stored = (uint16_t)buffer[14];
    crc_stored |= ((uint16_t)buffer[15] << 8);

    if (crc_calculated != crc_stored)
    {
        return 0U;
    }

    /* 还原扇区序号 */
    header->sector_sequence =
        (uint32_t)buffer[4] |
        ((uint32_t)buffer[5] << 8) |
        ((uint32_t)buffer[6] << 16) |
        ((uint32_t)buffer[7] << 24);

    if (header->sector_sequence == 0U)
    {
        return 0U;
    }

    return 1U;
}

/* =========================================================
 * 写入扇区头部
 *
 * 注意：本函数不负责擦除扇区。
 * 调用前必须保证扇区头部区域处于擦除状态。
 * ========================================================= */

uint8_t ENV_Storage_WriteSectorHeader(
    uint32_t sector_index,
    uint32_t sector_sequence)
{
    uint32_t address;
    uint8_t buffer[ENV_STORAGE_SECTOR_HEADER_SIZE];

    if (sector_index >= ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    if (sector_sequence == 0U)
    {
        return 0U;
    }

    address = ENV_STORAGE_HISTORY_START +
              sector_index * ENV_FLASH_SECTOR_SIZE;

    ENV_Storage_EncodeSectorHeader(sector_sequence, buffer);

    if (W25Q64_PageProgram(
            address,
            buffer,
            ENV_STORAGE_SECTOR_HEADER_SIZE) != HAL_OK)
    {
        return 0U;
    }

    return 1U;
}

/* =========================================================
 * 读取并校验扇区头部
 * ========================================================= */

uint8_t ENV_Storage_ReadSectorHeader(
    uint32_t sector_index,
    ENV_SectorHeader_t *header)
{
    uint32_t address;
    uint8_t buffer[ENV_STORAGE_SECTOR_HEADER_SIZE];

    if (header == 0)
    {
        return 0U;
    }

    if (sector_index >= ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    address = ENV_STORAGE_HISTORY_START +
              sector_index * ENV_FLASH_SECTOR_SIZE;

    if (W25Q64_ReadData(
            address,
            buffer,
            ENV_STORAGE_SECTOR_HEADER_SIZE) != HAL_OK)
    {
        return 0U;
    }

    return ENV_Storage_DecodeSectorHeader(buffer, header);
}


/* =========================================================
 * 连续追加存储状态
 * ========================================================= */

/* 当前使用的扇区编号 */
volatile uint32_t g_env_storage_active_sector = 0xFFFFFFFFUL;

/* 下一个可使用的记录槽编号，范围0~255 */
volatile uint16_t g_env_storage_next_slot = 0U;

/* 当前扇区已使用的记录数量 */
volatile uint16_t g_env_storage_used_slots = 0U;


/* 检查16字节是否全部为0xFF */
static uint8_t ENV_Storage_IsErased(
    const uint8_t *buffer,
    uint16_t length)
{
    uint16_t i;

    for (i = 0U; i < length; i++)
    {
        if (buffer[i] != 0xFFU)
        {
            return 0U;
        }
    }

    return 1U;
}


/* =========================================================
 * 初始化指定扇区
 *
 * 1. 检查扇区头部
 * 2. 扫描所有记录位置
 * 3. 找到最后一个已使用位置
 * 4. 恢复下一个写入位置
 *
 * 本函数只读取Flash，不擦除、不写入。
 * ========================================================= */

uint8_t ENV_Storage_InitSector(uint32_t sector_index)
{
    uint32_t sector_address;
    uint32_t record_address;

    uint16_t slot;
    uint16_t last_used_slot = 0xFFFFU;

    uint8_t buffer[ENV_STORAGE_RECORD_SIZE];

    ENV_SectorHeader_t header;

    /* 检查扇区编号 */
    if (sector_index >= ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    /* 必须存在有效扇区头部 */
    if (ENV_Storage_ReadSectorHeader(
            sector_index,
            &header) == 0U)
    {
        return 0U;
    }

    sector_address =
        ENV_STORAGE_HISTORY_START +
        sector_index * ENV_FLASH_SECTOR_SIZE;

    /* 扫描该扇区的全部255个记录位置 */
    for (slot = 0U;
         slot < ENV_STORAGE_RECORDS_PER_SECTOR;
         slot++)
    {
        record_address =
            sector_address +
            ENV_STORAGE_SECTOR_HEADER_SIZE +
            (uint32_t)slot * ENV_STORAGE_RECORD_SIZE;

        if (W25Q64_ReadData(
                record_address,
                buffer,
                ENV_STORAGE_RECORD_SIZE) != HAL_OK)
        {
            return 0U;
        }

        /*
         * 只要不是全FF，就认为该槽已经被使用。
         * 即使CRC错误，也不能覆盖，因为Flash不能直接
         * 将已经写入的0重新变回1。
         */
        if (ENV_Storage_IsErased(
                buffer,
                ENV_STORAGE_RECORD_SIZE) == 0U)
        {
            last_used_slot = slot;
        }
    }

    /* 恢复下一个写入位置 */
    if (last_used_slot == 0xFFFFU)
    {
        g_env_storage_next_slot = 0U;
        g_env_storage_used_slots = 0U;
    }
    else
    {
        g_env_storage_next_slot =
            last_used_slot + 1U;

        g_env_storage_used_slots =
            last_used_slot + 1U;
    }

    g_env_storage_active_sector = sector_index;

    return 1U;
}

static uint8_t ENV_Storage_PrepareNextSector(void);

/* =========================================================
 * 追加一条记录
 *
 * 当前阶段只允许在初始化的扇区内追加。
 * 扇区写满后返回失败，不自动擦除或切换扇区。
 * ========================================================= */

uint8_t ENV_Storage_AppendRecord(
    const ENV_Record_t *record,
    uint32_t *written_address)
{
    uint32_t address;

    ENV_Record_t readback;

    if ((record == 0) || (written_address == 0))
    {
        return 0U;
    }

    if (g_env_storage_active_sector >=
        ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    /* 当前扇区已经写满，准备下一个扇区 */
    if (g_env_storage_next_slot >=
        ENV_STORAGE_RECORDS_PER_SECTOR)
    {
        if (ENV_Storage_PrepareNextSector() == 0U)
        {
            return 0U;
        }
    }

    address =
        ENV_STORAGE_HISTORY_START +
        g_env_storage_active_sector * ENV_FLASH_SECTOR_SIZE +
        ENV_STORAGE_SECTOR_HEADER_SIZE +
        (uint32_t)g_env_storage_next_slot *
        ENV_STORAGE_RECORD_SIZE;

    /*
     * 先占用这个槽位。
     * 即使后续写入异常，也不在本次运行中重复写同一位置。
     */
    g_env_storage_next_slot++;
    g_env_storage_used_slots++;

    if (ENV_Storage_WriteRecord(address, record) == 0U)
    {
        return 0U;
    }

    /* 写入后立即回读校验 */
    if (ENV_Storage_ReadRecord(address, &readback) == 0U)
    {
        return 0U;
    }

    if ((readback.sequence != record->sequence) ||
        (readback.timestamp != record->timestamp) ||
        (readback.temperature != record->temperature) ||
        (readback.humidity != record->humidity) ||
        (readback.flags != record->flags))
    {
        return 0U;
    }

    *written_address = address;

    return 1U;
}


/* =========================================================
 * 历史存储区管理
 * 当前版本：顺序使用，不循环覆盖
 * ========================================================= */

/* 检查一个扇区是否全部为0xFF */
static uint8_t ENV_Storage_IsSectorErased(uint32_t sector_index)
{
    uint8_t buffer[ENV_FLASH_PAGE_SIZE];
    uint32_t address;
    uint16_t i;

    if (sector_index >= ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    address = ENV_STORAGE_HISTORY_START +
              sector_index * ENV_FLASH_SECTOR_SIZE;

    for (i = 0U; i < ENV_FLASH_SECTOR_SIZE;
         i += ENV_FLASH_PAGE_SIZE)
    {
        if (W25Q64_ReadData(
                address + i,
                buffer,
                ENV_FLASH_PAGE_SIZE) != HAL_OK)
        {
            return 0U;
        }

        if (ENV_Storage_IsErased(buffer, ENV_FLASH_PAGE_SIZE) == 0U)
        {
            return 0U;
        }
    }

    return 1U;
}


/* =========================================================
 * 初始化历史存储区
 *
 * 扫描全部扇区头部，找到序号最大的有效扇区。
 * 不擦除已有有效扇区。
 * ========================================================= */

uint8_t ENV_Storage_Init(void)
{
    uint32_t sector_index;
    uint32_t latest_sector_index = 0U;
    uint32_t latest_sequence = 0U;

    uint8_t found = 0U;

    ENV_SectorHeader_t header;

    /* 扫描全部1024个扇区头部 */
    for (sector_index = 0U;
         sector_index < ENV_STORAGE_HISTORY_SECTORS;
         sector_index++)
    {
        if (ENV_Storage_ReadSectorHeader(
                sector_index,
                &header) == 1U)
        {
            if ((found == 0U) ||
                (header.sector_sequence > latest_sequence))
            {
                found = 1U;
                latest_sequence = header.sector_sequence;
                latest_sector_index = sector_index;
            }
        }
    }

    /* 没有找到有效扇区头部 */
    if (found == 0U)
    {
        /*
         * 只有第0扇区完全空白时才允许初始化。
         * 如果存在非空数据但没有有效头部，则停止，
         * 避免误擦除可能需要保留的数据。
         */
        if (ENV_Storage_IsSectorErased(0U) == 0U)
        {
            return 0U;
        }

        if (W25Q64_EraseSector4K(
                ENV_STORAGE_HISTORY_START) != HAL_OK)
        {
            return 0U;
        }

        if (ENV_Storage_WriteSectorHeader(0U, 1U) == 0U)
        {
            return 0U;
        }

        latest_sector_index = 0U;
    }

    /* 恢复最新扇区的记录写入位置 */
    if (ENV_Storage_InitSector(latest_sector_index) == 0U)
    {
        return 0U;
    }

    return 1U;
}


/* 获取当前活动扇区 */
uint32_t ENV_Storage_GetActiveSector(void)
{
    return g_env_storage_active_sector;
}


/* 获取当前下一个记录槽 */
uint16_t ENV_Storage_GetNextSlot(void)
{
    return g_env_storage_next_slot;
}


/* =========================================================
 * 准备下一个历史数据扇区
 *
 * 当前版本只向后顺序使用，不循环覆盖。
 * 只有当前扇区写满后才调用。
 * ========================================================= */

static uint8_t ENV_Storage_PrepareNextSector(void)
{
    uint32_t next_sector;
    uint32_t next_sequence;

    ENV_SectorHeader_t current_header;
    ENV_SectorHeader_t next_header;

    /* 当前扇区编号检查 */
    if (g_env_storage_active_sector >=
        ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    /* 最后一个扇区之后没有可用空间 */
    next_sector = g_env_storage_active_sector + 1U;

    if (next_sector >= ENV_STORAGE_HISTORY_SECTORS)
    {
        return 0U;
    }

    /* 读取当前扇区头部 */
    if (ENV_Storage_ReadSectorHeader(
            g_env_storage_active_sector,
            &current_header) == 0U)
    {
        return 0U;
    }

    /* 防止扇区序号溢出 */
    if (current_header.sector_sequence == 0xFFFFFFFFUL)
    {
        return 0U;
    }

    next_sequence = current_header.sector_sequence + 1U;

    /*
     * 如果下一个扇区已有有效头部，则拒绝擦除。
     * 避免意外破坏已有历史数据。
     */
    if (ENV_Storage_ReadSectorHeader(
            next_sector,
            &next_header) == 1U)
    {
        return 0U;
    }

    /*
    * 只有整个下一个扇区完全空白，才允许使用。
    * 如果存在任何非0xFF数据，先停止，不自动擦除。
    */
    if (ENV_Storage_IsSectorErased(next_sector) == 0U)
    {
        return 0U;
    }

    /* 写入新的扇区头部 */
    if (ENV_Storage_WriteSectorHeader(
            next_sector,
            next_sequence) == 0U)
    {
        return 0U;
    }

    /* 初始化新扇区的记录位置 */
    if (ENV_Storage_InitSector(next_sector) == 0U)
    {
        return 0U;
    }

    return 1U;
}
