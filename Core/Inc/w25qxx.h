
#ifndef __W25QXX_H
#define __W25QXX_H

#include "main.h"
#include <stdint.h>

/* 读取 JEDEC ID */
HAL_StatusTypeDef W25Q64_ReadJEDEC_ID(uint8_t *id);

/* 读取状态寄存器1 */
HAL_StatusTypeDef W25Q64_ReadStatusReg1(uint8_t *status);

/* 从指定地址读取数据 */
HAL_StatusTypeDef W25Q64_ReadData(
    uint32_t address,
    uint8_t *buffer,
    uint16_t length
);

/* 擦除指定的4KB扇区 */
HAL_StatusTypeDef W25Q64_EraseSector4K(uint32_t address);

/* 向 Flash 写入数据（单页编程） */
HAL_StatusTypeDef W25Q64_PageProgram(
    uint32_t address,
    const uint8_t *buffer,
    uint16_t length
);

#endif
