
#ifndef __W25QXX_H
#define __W25QXX_H

#include "main.h"
#include <stdint.h>

/* 读取 W25Q64 的 JEDEC ID */
HAL_StatusTypeDef W25Q64_ReadJEDEC_ID(uint8_t *id);

#endif
