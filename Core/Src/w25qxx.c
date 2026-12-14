
#include "w25qxx.h"
#include "spi.h"

/* W25Q64 片选控制 */
#define W25Q64_CS_LOW() \
    HAL_GPIO_WritePin(W25Q64_CS_GPIO_Port, W25Q64_CS_Pin, GPIO_PIN_RESET)

#define W25Q64_CS_HIGH() \
    HAL_GPIO_WritePin(W25Q64_CS_GPIO_Port, W25Q64_CS_Pin, GPIO_PIN_SET)

/*
 * 读取 JEDEC ID
 *
 * 指令：0x9F
 * 返回：
 * id[0] = 厂商 ID
 * id[1] = 存储器类型
 * id[2] = 容量标识
 */
HAL_StatusTypeDef W25Q64_ReadJEDEC_ID(uint8_t *id)
{
    uint8_t tx_data[4] =
    {
        0x9F,
        0xFF,
        0xFF,
        0xFF
    };

    uint8_t rx_data[4] = {0};

    HAL_StatusTypeDef status;

    if (id == NULL)
    {
        return HAL_ERROR;
    }

    /* 选中 Flash */
    W25Q64_CS_LOW();

    /* 发送读取 JEDEC ID 指令，同时接收数据 */
    status = HAL_SPI_TransmitReceive(
        &hspi2,
        tx_data,
        rx_data,
        4,
        100
    );

    /* 无论通信成功与否，都释放片选 */
    W25Q64_CS_HIGH();

    if (status != HAL_OK)
    {
        return status;
    }

    /* 第一个接收字节是指令期间的无效数据 */
    id[0] = rx_data[1];
    id[1] = rx_data[2];
    id[2] = rx_data[3];

    return HAL_OK;
}
