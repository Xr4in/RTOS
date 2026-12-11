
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

/* Wi-Fi 异步事件状态 */
volatile uint8_t g_esp8266_wifi_connected = 0;
volatile uint8_t g_esp8266_wifi_got_ip = 0;

/* 用于识别跨多次 DMA 接收的异步事件 */
static char esp8266_event_buffer[32] = {0};
static uint8_t esp8266_event_buffer_len = 0;

/* TCP 异步事件状态 */
volatile uint8_t g_esp8266_tcp_connected = 0;
volatile uint8_t g_esp8266_tcp_closed = 0;

/* ================= AT 命令管理内部变量 ================= */

#define ESP8266_AT_RESPONSE_SIZE    256U
#define ESP8266_AT_READ_CHUNK_SIZE  64U

static ESP8266_AT_Result esp8266_at_result =
    ESP8266_AT_RESULT_IDLE;

static uint32_t esp8266_at_start_tick = 0;
static uint32_t esp8266_at_timeout_ms = 0;

static char esp8266_at_response[ESP8266_AT_RESPONSE_SIZE];
static uint16_t esp8266_at_response_len = 0;

/* ESP8266 原始串口接收记录，仅用于调试 */
#define ESP8266_RX_LOG_SIZE 512U

volatile uint16_t g_esp8266_rx_log_len = 0U;
char g_esp8266_rx_log[ESP8266_RX_LOG_SIZE] = {0};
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

/* ================= AT 命令管理 ================= */

/*
 * 启动一条 AT 命令。
 * 本函数只负责清理旧数据和发送命令，不等待响应。
 */
ESP8266_AT_Result ESP8266_AT_Start(
    const char *command,
    uint32_t timeout_ms)
{
    uint8_t discard[64];

    if (command == NULL || timeout_ms == 0U)
    {
        return ESP8266_AT_RESULT_SEND_ERROR;
    }

    /* 上一条命令尚未结束时，不允许启动新命令 */
    if (esp8266_at_result == ESP8266_AT_RESULT_WAITING)
    {
        return ESP8266_AT_RESULT_WAITING;
    }

    /* 清理上一条命令遗留的接收数据 */
    while (ESP8266_Available() > 0U)
    {
        (void)ESP8266_Read(discard, sizeof(discard));
    }

    /* 清空本次响应缓存 */
    memset(esp8266_at_response, 0,
           sizeof(esp8266_at_response));

    esp8266_at_response_len = 0U;

    /* 清空原始串口记录，记录本条命令之后收到的数据 */
    memset(g_esp8266_rx_log, 0,
        sizeof(g_esp8266_rx_log));

    g_esp8266_rx_log_len = 0U;

    /* 清空 Wi-Fi 事件状态 */
    memset(esp8266_event_buffer, 0,
        sizeof(esp8266_event_buffer));

    esp8266_event_buffer_len = 0U;


    esp8266_at_timeout_ms = timeout_ms;

    /* 发送 AT 命令 */
    if (ESP8266_SendCommand(command) != HAL_OK)
    {
        esp8266_at_result = ESP8266_AT_RESULT_SEND_ERROR;
        return esp8266_at_result;
    }

    esp8266_at_start_tick = HAL_GetTick();

    esp8266_at_result = ESP8266_AT_RESULT_WAITING;

    return esp8266_at_result;
}


/*
 * AT 命令和 Wi-Fi 异步事件处理。
 *
 * 即使 AT 命令已经收到 OK，也继续读取串口，
 * 防止遗漏稍后到达的 WIFI CONNECTED / WIFI GOT IP。
 */
void ESP8266_AT_Process(void)
{
    uint8_t rx_data[ESP8266_AT_READ_CHUNK_SIZE];
    uint16_t rx_len;
    uint16_t i;

    rx_len = ESP8266_Read(rx_data, sizeof(rx_data));

    for (i = 0U; i < rx_len; i++)
    {

            /* ================= 保存原始串口接收数据 ================= */

    if (g_esp8266_rx_log_len <
        (ESP8266_RX_LOG_SIZE - 1U))
    {
        g_esp8266_rx_log[
            g_esp8266_rx_log_len++
        ] = (char)rx_data[i];

        /* 始终保证字符串以 '\0' 结束 */
        g_esp8266_rx_log[
            g_esp8266_rx_log_len
        ] = '\0';
    }
        
        /* ================= 按完整行识别异步事件 ================= */

    /* 将收到的字符放入事件行缓存 */
    if (esp8266_event_buffer_len <
        (sizeof(esp8266_event_buffer) - 1U))
    {
        esp8266_event_buffer[
            esp8266_event_buffer_len++
        ] = (char)rx_data[i];
    }
    else
    {
        /* 一行过长，丢弃异常缓存，避免误识别 */
        esp8266_event_buffer_len = 0U;
        memset(esp8266_event_buffer, 0,
            sizeof(esp8266_event_buffer));
    }

    /* 收到换行符，说明一行数据已经接收完整 */
    if (rx_data[i] == '\n')
    {
        esp8266_event_buffer[
            esp8266_event_buffer_len
        ] = '\0';

        /* Wi-Fi 已连接 */
        if (strstr(esp8266_event_buffer,
                "WIFI CONNECTED") != NULL)
        {
            g_esp8266_wifi_connected = 1U;
        }

        /* Wi-Fi 已获取 IP */
        if (strstr(esp8266_event_buffer,
                "WIFI GOT IP") != NULL)
        {
            g_esp8266_wifi_got_ip = 1U;
        }

        /* TCP 连接成功 */
        if ((strcmp(esp8266_event_buffer, "CONNECT\r\n") == 0) ||
            (strcmp(esp8266_event_buffer, "CONNECT\n") == 0) ||
            (strstr(esp8266_event_buffer, ",CONNECT") != NULL) ||
            (strstr(esp8266_event_buffer, "ALREADY CONNECTED") != NULL))
        {
            g_esp8266_tcp_connected = 1U;
            g_esp8266_tcp_closed = 0U;
        }

        /* TCP 连接关闭 */
        if (strstr(esp8266_event_buffer, "CLOSED") != NULL)
        {
            g_esp8266_tcp_connected = 0U;
            g_esp8266_tcp_closed = 1U;
        }

        /* Wi-Fi 断开 */
        if (strstr(esp8266_event_buffer,
                "WIFI DISCONNECT") != NULL)
        {
            g_esp8266_wifi_connected = 0U;
            g_esp8266_wifi_got_ip = 0U;

            g_esp8266_tcp_connected = 0U;
            g_esp8266_tcp_closed = 1U;
        }

        /*
        * 关键：完整识别一行后立即清空缓存。
        * 下一行事件不会受到上一行残留数据影响。
        */
        memset(esp8266_event_buffer, 0,
            sizeof(esp8266_event_buffer));

        esp8266_event_buffer_len = 0U;
    }

            /* ================= 保存 AT 命令响应 ================= */

            if (esp8266_at_result ==
                ESP8266_AT_RESULT_WAITING)
            {
                if (esp8266_at_response_len <
                    (ESP8266_AT_RESPONSE_SIZE - 1U))
                {
                    esp8266_at_response[
                        esp8266_at_response_len++
                    ] = (char)rx_data[i];
                }
                else
                {
                    esp8266_at_response[
                        ESP8266_AT_RESPONSE_SIZE - 1U
                    ] = '\0';

                    esp8266_at_result =
                        ESP8266_AT_RESULT_OVERFLOW;

                    return;
                }
            }
        }

        /* 保证响应字符串以 \0 结束 */
        esp8266_at_response[esp8266_at_response_len] = '\0';

        /* 已经结束的命令不再判断响应结果，但仍持续监听事件 */
        if (esp8266_at_result != ESP8266_AT_RESULT_WAITING)
        {
            return;
        }

        /* ================= 识别 CIPSEND 的 > 提示符 ================= */

        /*
        * ESP8266 的 > 提示符可能没有换行符。
        * 从响应末尾向前跳过空白字符，再检查是否为 >。
        */
        if (esp8266_at_response_len > 0U)
        {
            int16_t pos = (int16_t)esp8266_at_response_len - 1;

            while (pos >= 0)
            {
                char ch = esp8266_at_response[pos];

                if (ch == '\r' || ch == '\n' || ch == ' ')
                {
                    pos--;
                }
                else
                {
                    break;
                }
            }

            if (pos >= 0 && esp8266_at_response[pos] == '>')
            {
                esp8266_at_result = ESP8266_AT_RESULT_PROMPT;
                return;
            }
}

        /* ================= 识别数据发送结果 ================= */

        /* ESP8266 拒绝发送 */
        if (strstr(esp8266_at_response, "SEND FAIL") != NULL)
        {
            esp8266_at_result = ESP8266_AT_RESULT_ERROR;
            return;
        }

        /* ESP8266 已经完成数据发送 */
        if (strstr(esp8266_at_response, "SEND OK") != NULL)
        {
            esp8266_at_result = ESP8266_AT_RESULT_SEND_OK;
            return;
        }

        /* 判断 ESP8266 是否返回 ERROR */
        if ((strstr(esp8266_at_response, "ERROR") != NULL) ||
        (strstr(esp8266_at_response, "CONNECT FAIL") != NULL))
        {
            esp8266_at_result = ESP8266_AT_RESULT_ERROR;
            return;
        }

        /* 判断是否收到 OK */
        if ((strstr(esp8266_at_response, "\r\nOK\r\n") != NULL) ||
            (strstr(esp8266_at_response, "\nOK\r\n") != NULL) ||
            (strcmp(esp8266_at_response, "OK\r\n") == 0))
        {
            esp8266_at_result = ESP8266_AT_RESULT_OK;
            return;
        }

        /* 判断命令是否超时 */
        if ((HAL_GetTick() - esp8266_at_start_tick) >=
            esp8266_at_timeout_ms)
        {
            esp8266_at_result = ESP8266_AT_RESULT_TIMEOUT;
        }
}


/* 获取当前 AT 命令结果 */
ESP8266_AT_Result ESP8266_AT_GetResult(void)
{
    return esp8266_at_result;
}


/* 获取本次 AT 命令原始响应 */
const char *ESP8266_AT_GetResponse(void)
{
    return esp8266_at_response;
}

/*
 * 发送原始数据，例如 MQTT CONNECT 报文。
 *
 * 调用前必须先执行 AT+CIPSEND=长度，
 * 并且 ESP8266 已经返回 > 提示符。
 *
 * 注意：
 * 这里不能使用 strlen，因为 MQTT 报文中
 * 可能包含 0x00 等二进制数据。
 */
HAL_StatusTypeDef ESP8266_SendData(
    const uint8_t *data,
    uint16_t len)
{
    HAL_StatusTypeDef status;

    /* 检查参数 */
    if (data == NULL || len == 0U)
    {
        return HAL_ERROR;
    }

    /* 必须先收到 > 提示符 */
    if (esp8266_at_result != ESP8266_AT_RESULT_PROMPT)
    {
        return HAL_ERROR;
    }

    /*
     * 清空上一阶段 CIPSEND 的响应，
     * 接下来只记录 SEND OK 或 SEND FAIL。
     */
    memset(
        esp8266_at_response,
        0,
        sizeof(esp8266_at_response)
    );

    esp8266_at_response_len = 0U;

    /* 设置发送后的响应等待状态 */
    esp8266_at_start_tick = HAL_GetTick();
    esp8266_at_timeout_ms = 5000U;
    esp8266_at_result = ESP8266_AT_RESULT_WAITING;

    /* 直接发送原始二进制数据，不添加 CRLF */
    status = HAL_UART_Transmit(
        &huart1,
        (uint8_t *)data,
        len,
        1000U
    );

    if (status != HAL_OK)
    {
        esp8266_at_result = ESP8266_AT_RESULT_SEND_ERROR;
        return status;
    }

    return HAL_OK;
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
