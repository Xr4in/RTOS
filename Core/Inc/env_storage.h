
#ifndef __ENV_STORAGE_H
#define __ENV_STORAGE_H

#include <stdint.h>

/* =========================================================
 * W25Q64JV 温湿度历史存储分区定义
 * 芯片总容量：8 MB
 * 扇区大小：4 KB
 * ========================================================= */

/* W25Q64 基本参数 */
#define ENV_FLASH_TOTAL_SIZE          (8UL * 1024UL * 1024UL)
#define ENV_FLASH_SECTOR_SIZE         4096UL
#define ENV_FLASH_PAGE_SIZE           256UL

/* 管理区 A：0x000000 ~ 0x000FFF */
#define ENV_STORAGE_INFO_A_START      0x000000UL
#define ENV_STORAGE_INFO_A_SIZE       0x001000UL

/* 管理区 B：0x001000 ~ 0x001FFF */
#define ENV_STORAGE_INFO_B_START      0x001000UL
#define ENV_STORAGE_INFO_B_SIZE       0x001000UL

/* 历史数据区：0x002000 ~ 0x401FFF */
#define ENV_STORAGE_HISTORY_START     0x002000UL
#define ENV_STORAGE_HISTORY_SIZE      0x400000UL
#define ENV_STORAGE_HISTORY_END       \
    (ENV_STORAGE_HISTORY_START + ENV_STORAGE_HISTORY_SIZE)

/* 扩展预留区：0x402000 ~ 0x7FFFFF */
#define ENV_STORAGE_EXT_START         ENV_STORAGE_HISTORY_END
#define ENV_STORAGE_EXT_SIZE          \
    (ENV_FLASH_TOTAL_SIZE - ENV_STORAGE_EXT_START)

/* 历史数据区扇区参数 */
#define ENV_STORAGE_HISTORY_SECTORS   1024UL

/* 每个扇区前16字节用于扇区管理信息 */
#define ENV_STORAGE_SECTOR_HEADER_SIZE  16U

/* 每条温湿度记录固定16字节 */
#define ENV_STORAGE_RECORD_SIZE         16U

/* 每个扇区可保存的记录数量 */
#define ENV_STORAGE_RECORDS_PER_SECTOR  \
    ((ENV_FLASH_SECTOR_SIZE - ENV_STORAGE_SECTOR_HEADER_SIZE) / \
      ENV_STORAGE_RECORD_SIZE)

/* 历史记录总容量 */
#define ENV_STORAGE_MAX_RECORDS        \
    (ENV_STORAGE_HISTORY_SECTORS * ENV_STORAGE_RECORDS_PER_SECTOR)

/* 当前规划的记录周期：5秒 */
#define ENV_STORAGE_RECORD_INTERVAL_MS  5000UL


/* =========================================================
 * 温湿度历史记录格式
 * ========================================================= */

/* 记录标志位 */
#define ENV_RECORD_FLAG_DATA_VALID    0x01U
#define ENV_RECORD_FLAG_TIME_VALID    0x02U

/* 一条历史记录的数据结构 */
typedef struct
{
    uint32_t sequence;       /* 记录序号 */
    uint32_t timestamp;      /* Unix时间戳，单位秒 */

    int16_t  temperature;    /* 温度，实际值 = temperature / 100 */
    uint16_t humidity;       /* 湿度，实际值 = humidity / 100 */

    uint8_t  flags;          /* 状态标志 */
    uint8_t  reserved;       /* 保留字段 */

} ENV_Record_t;

/* CRC16计算 */
uint16_t ENV_Storage_CRC16(const uint8_t *data, uint16_t length);

/* 将记录编码为16字节 */
uint8_t ENV_Storage_EncodeRecord(
    const ENV_Record_t *record,
    uint8_t buffer[ENV_STORAGE_RECORD_SIZE]);

/* 将16字节解码为记录，并检查CRC */
uint8_t ENV_Storage_DecodeRecord(
    const uint8_t buffer[ENV_STORAGE_RECORD_SIZE],
    ENV_Record_t *record);

/* 将一条记录写入指定Flash地址 */
uint8_t ENV_Storage_WriteRecord(
    uint32_t address,
    const ENV_Record_t *record);

/* 从指定Flash地址读取一条记录并校验CRC */
uint8_t ENV_Storage_ReadRecord(
    uint32_t address,
    ENV_Record_t *record);

#endif
