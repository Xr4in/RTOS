
#include "esp8266.h"
#include "usart.h"
#include <string.h>

/* DMA 硬件接收缓冲区 */
#define ESP8266_DMA_RX_SIZE       256U

/* 软件环形接收缓冲区 */
#define ESP8266_RING_SIZE         512U

static uint8_t esp8266_dma_rx[ESP8266_DMA_RX_SIZE];
static uint8_t esp8266_rx_ring[ESP8266_RING_SIZE];

/* DMA 上一次处理到的位置 */
static volatile uint16_t esp8266_dma_old_pos = 0;

/* 软件环形缓冲区读写位置 */
static volatile uint16_t esp8266_ring_head = 0;
static volatile uint16_t esp8266_ring_tail = 0;

/* 最近一次 UART 错误发生的时间 */
static volatile uint32_t esp8266_last_error_tick = 0;

/* 接收诊断变量 */
volatile uint32_t g_esp8266_rx_count = 0;
volatile uint32_t g_esp8266_rx_overflow = 0;
volatile uint32_t g_esp8266_rx_error = 0;
volatile uint32_t g_esp8266_uart_error_code = 0;
volatile uint8_t g_esp8266_rx_recover_pending = 0;
volatile uint32_t g_esp8266_rx_recover_count = 0;

/*
 * 将 DMA 缓冲区中新收到的数据搬运到软件环形缓冲区。
 * 由 HAL_UARTEx_RxEventCallback 在中断上下文中调用。
 */

static void ESP8266_DMA_Process(uint16_t size)
{
    uint16_t new_pos;

    if (size > ESP8266_DMA_RX_SIZE)
    {
        size = ESP8266_DMA_RX_SIZE;
    }

    /* DMA 到达缓冲区末尾时，下一位置回到 0 */
    new_pos = (size >= ESP8266_DMA_RX_SIZE) ? 0U : size;

    while (esp8266_dma_old_pos != new_pos)
    {
        uint8_t data = esp8266_dma_rx[esp8266_dma_old_pos];

        uint16_t next = (uint16_t)(
            (esp8266_ring_head + 1U) % ESP8266_RING_SIZE
        );

        if (next != esp8266_ring_tail)
        {
            esp8266_rx_ring[esp8266_ring_head] = data;
            esp8266_ring_head = next;
            g_esp8266_rx_count++;
        }
        else
        {
            g_esp8266_rx_overflow++;
        }

        esp8266_dma_old_pos++;

        if (esp8266_dma_old_pos >= ESP8266_DMA_RX_SIZE)
        {
            esp8266_dma_old_pos = 0;
        }
    }
}

/*
 * 发送一条 ESP8266 AT 命令。
 * 调用时不需要附加 \r\n，例如传入 "AT" 即可。
 */
HAL_StatusTypeDef ESP8266_SendCommand(const char *command)
{
    uint8_t tx_buffer[128];
    uint16_t length;

    if (command == NULL)
    {
        return HAL_ERROR;
    }

    length = (uint16_t)strlen(command);

    /* 预留两个字节存放 \r\n */
    if (length == 0U || length > 126U)
    {
        return HAL_ERROR;
    }

    memcpy(tx_buffer, command, length);

    tx_buffer[length] = '\r';
    tx_buffer[length + 1U] = '\n';

    return HAL_UART_Transmit(
        &huart1,
        tx_buffer,
        length + 2U,
        100U
    );
}

/* 初始化 DMA + IDLE 接收 */
HAL_StatusTypeDef ESP8266_Init(void)
{
    esp8266_dma_old_pos = 0;

    esp8266_ring_head = 0;
    esp8266_ring_tail = 0;

    g_esp8266_rx_count = 0;
    g_esp8266_rx_overflow = 0;
    g_esp8266_rx_error = 0;
    g_esp8266_uart_error_code = 0;
    g_esp8266_rx_recover_pending = 0;
    g_esp8266_rx_recover_count = 0;

    return HAL_UARTEx_ReceiveToIdle_DMA(
        &huart1,
        esp8266_dma_rx,
        ESP8266_DMA_RX_SIZE
    );
}

/*
 * 在任务上下文中恢复 USART1 DMA 接收。
 */
void ESP8266_ProcessRecovery(void)
{
    HAL_StatusTypeDef status;

    if (g_esp8266_rx_recover_pending == 0U)
    {
        return;
    }

    /* UART 错误发生后，等待 2 秒再恢复 DMA */
    if ((HAL_GetTick() - esp8266_last_error_tick) < 2000U)
    {
        return;
    }

    /* 清除恢复请求，避免重复处理 */
    g_esp8266_rx_recover_pending = 0U;

    /* 停止原来的 DMA 接收 */
    (void)HAL_UART_DMAStop(&huart1);

    /* 清理 UART 错误状态 */
    __HAL_UART_CLEAR_IDLEFLAG(&huart1);
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    __HAL_UART_CLEAR_NEFLAG(&huart1);
    __HAL_UART_CLEAR_FEFLAG(&huart1);
    __HAL_UART_CLEAR_PEFLAG(&huart1);

    /* 重新开始 DMA + IDLE 接收 */
    esp8266_dma_old_pos = 0U;

    status = HAL_UARTEx_ReceiveToIdle_DMA(
        &huart1,
        esp8266_dma_rx,
        ESP8266_DMA_RX_SIZE
    );

    if (status == HAL_OK)
    {
        g_esp8266_rx_recover_count++;
    }
    else
    {
        /* 重启失败，保留恢复请求，等待下一次任务处理 */
        g_esp8266_rx_recover_pending = 1U;
    }
}

/* 查询接收缓冲区字节数 */
uint16_t ESP8266_Available(void)
{
    uint16_t head = esp8266_ring_head;
    uint16_t tail = esp8266_ring_tail;

    if (head >= tail)
    {
        return (uint16_t)(head - tail);
    }

    return (uint16_t)(ESP8266_RING_SIZE - tail + head);
}


/* 从软件环形缓冲区读取数据 */
uint16_t ESP8266_Read(uint8_t *data, uint16_t max_len)
{
    uint16_t count = 0;

    if (data == NULL || max_len == 0U)
    {
        return 0;
    }

    while ((count < max_len) &&
           (esp8266_ring_tail != esp8266_ring_head))
    {
        data[count++] = esp8266_rx_ring[esp8266_ring_tail];

        esp8266_ring_tail++;

        if (esp8266_ring_tail >= ESP8266_RING_SIZE)
        {
            esp8266_ring_tail = 0;
        }
    }

    return count;
}


/*
 * HAL UART DMA 接收事件回调。
 * 在 DMA 半满、全满或串口 IDLE 时可能触发。
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart,
                                uint16_t Size)
{
    if (huart->Instance == USART1)
    {
        ESP8266_DMA_Process(Size);
    }
}


/* UART 错误回调 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        g_esp8266_rx_error++;
        g_esp8266_uart_error_code |= huart->ErrorCode;

        /* 记录错误发生时间 */
        esp8266_last_error_tick = HAL_GetTick();

        g_esp8266_rx_recover_pending = 1U;
    }
}
