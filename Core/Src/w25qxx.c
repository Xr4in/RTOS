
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


/*
 * 读取状态寄存器1
 *
 * 指令：0x05
 *
 * 返回：
 * status[0] = 状态寄存器1
 */
HAL_StatusTypeDef W25Q64_ReadStatusReg1(uint8_t *status)
{
    uint8_t tx_data[2] =
    {
        0x05,
        0xFF
    };

    uint8_t rx_data[2] = {0};

    HAL_StatusTypeDef result;

    if (status == NULL)
    {
        return HAL_ERROR;
    }

    /* 选中 Flash */
    W25Q64_CS_LOW();

    /* 发送读取状态寄存器指令 */
    result = HAL_SPI_TransmitReceive(
        &hspi2,
        tx_data,
        rx_data,
        2,
        100
    );

    /* 释放片选 */
    W25Q64_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }

    *status = rx_data[1];

    return HAL_OK;
}


/*
 * 从 W25Q64 指定地址读取数据
 *
 * 指令：0x03
 * 地址：24 位
 *
 * address：Flash 起始地址
 * buffer：数据接收缓冲区
 * length：读取字节数
 */
HAL_StatusTypeDef W25Q64_ReadData(
    uint32_t address,
    uint8_t *buffer,
    uint16_t length)
{
    uint8_t command[4];
    HAL_StatusTypeDef result;

    /* 参数检查 */
    if ((buffer == NULL) || (length == 0U))
    {
        return HAL_ERROR;
    }

    /* W25Q64 容量为 8MB，地址范围 0x000000~0x7FFFFF */
    if ((address > 0x7FFFFFUL) ||
        ((uint32_t)length > (0x800000UL - address)))
    {
        return HAL_ERROR;
    }

    /* 读取数据指令和 24 位地址 */
    command[0] = 0x03;
    command[1] = (uint8_t)(address >> 16);
    command[2] = (uint8_t)(address >> 8);
    command[3] = (uint8_t)address;

    /* 选中 Flash */
    W25Q64_CS_LOW();

    /* 发送读取指令和地址 */
    result = HAL_SPI_Transmit(
        &hspi2,
        command,
        4,
        100
    );

    /* 读取指定长度的数据 */
    if (result == HAL_OK)
    {
        result = HAL_SPI_Receive(
            &hspi2,
            buffer,
            length,
            100
        );
    }

    /* 释放片选 */
    W25Q64_CS_HIGH();

    return result;
}

/*
 * 写使能
 * 指令：0x06
 */
static HAL_StatusTypeDef W25Q64_WriteEnable(void)
{
    uint8_t command = 0x06;
    HAL_StatusTypeDef result;

    W25Q64_CS_LOW();

    result = HAL_SPI_Transmit(
        &hspi2,
        &command,
        1,
        100
    );

    W25Q64_CS_HIGH();

    return result;
}

/*
 * 等待 Flash 内部操作完成
 *
 * BUSY 位清零表示操作完成
 * timeout_ms：最大等待时间
 */
static HAL_StatusTypeDef W25Q64_WaitReady(uint32_t timeout_ms)
{
    uint8_t status;
    uint32_t start_tick = HAL_GetTick();

    while ((HAL_GetTick() - start_tick) < timeout_ms)
    {
        if (W25Q64_ReadStatusReg1(&status) != HAL_OK)
        {
            return HAL_ERROR;
        }

        /* Bit 0 = 0，Flash 已空闲 */
        if ((status & 0x01U) == 0U)
        {
            return HAL_OK;
        }
    }

    return HAL_TIMEOUT;
}

/*
 * 擦除指定的4KB扇区
 *
 * 指令：0x20
 * address：扇区内任意地址均可，
 *          内部会自动对齐到4KB边界。
 */
HAL_StatusTypeDef W25Q64_EraseSector4K(uint32_t address)
{
    uint8_t command[4];
    HAL_StatusTypeDef result;

    /* 检查地址范围 */
    if (address > 0x7FFFFFUL)
    {
        return HAL_ERROR;
    }

    /* 等待 Flash 空闲 */
    result = W25Q64_WaitReady(1000U);

    if (result != HAL_OK)
    {
        return result;
    }

    /* 发送写使能 */
    result = W25Q64_WriteEnable();

    if (result != HAL_OK)
    {
        return result;
    }

    /* 4KB 扇区地址对齐 */
    address &= 0x7FF000UL;

    /* 4KB 扇区擦除指令和24位地址 */
    command[0] = 0x20;
    command[1] = (uint8_t)(address >> 16);
    command[2] = (uint8_t)(address >> 8);
    command[3] = (uint8_t)address;

    /* 发送擦除命令 */
    W25Q64_CS_LOW();

    result = HAL_SPI_Transmit(
        &hspi2,
        command,
        4,
        100
    );

    W25Q64_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }

    /* 等待内部擦除完成 */
    return W25Q64_WaitReady(5000U);
}


/*
 * W25Q64 单页编程
 *
 * 指令：0x02
 * 最大长度：256字节
 * 不允许跨越256字节页边界
 */
HAL_StatusTypeDef W25Q64_PageProgram(
    uint32_t address,
    const uint8_t *buffer,
    uint16_t length)
{
    uint8_t command[4];
    uint8_t status;
    HAL_StatusTypeDef result;

    /* 参数检查 */
    if ((buffer == NULL) ||
        (length == 0U) ||
        (length > 256U))
    {
        return HAL_ERROR;
    }

    /* 检查Flash地址范围 */
    if ((address > 0x7FFFFFUL) ||
        ((uint32_t)length > (0x800000UL - address)))
    {
        return HAL_ERROR;
    }

    /* 检查是否跨越256字节页边界 */
    if (((address & 0xFFUL) + length) > 256UL)
    {
        return HAL_ERROR;
    }

    /* 等待Flash空闲 */
    result = W25Q64_WaitReady(1000U);

    if (result != HAL_OK)
    {
        return result;
    }

    /* 写使能 */
    result = W25Q64_WriteEnable();

    if (result != HAL_OK)
    {
        return result;
    }

    /* 检查WEL是否置位 */
    result = W25Q64_ReadStatusReg1(&status);

    if (result != HAL_OK)
    {
        return result;
    }

    if ((status & 0x02U) == 0U)
    {
        return HAL_ERROR;
    }

    /* 组装页编程指令和24位地址 */
    command[0] = 0x02;
    command[1] = (uint8_t)(address >> 16);
    command[2] = (uint8_t)(address >> 8);
    command[3] = (uint8_t)address;

    /* 选中Flash */
    W25Q64_CS_LOW();

    /* 发送编程指令和地址 */
    result = HAL_SPI_Transmit(
        &hspi2,
        command,
        4,
        100
    );

    /* 发送待写入的数据 */
    if (result == HAL_OK)
    {
        result = HAL_SPI_Transmit(
            &hspi2,
            (uint8_t *)buffer,
            length,
            100
        );
    }

    /* 释放片选，启动内部编程 */
    W25Q64_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }

    /* 等待内部编程完成 */
    return W25Q64_WaitReady(5000U);
}
