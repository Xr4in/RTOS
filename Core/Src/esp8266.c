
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

/* ================= TCP 独立接收缓冲区 ================= */

#define ESP8266_TCP_RING_SIZE 512U

static uint8_t esp8266_tcp_ring[ESP8266_TCP_RING_SIZE];

static volatile uint16_t esp8266_tcp_head = 0U;
static volatile uint16_t esp8266_tcp_tail = 0U;

/* TCP 接收缓冲区溢出计数 */
volatile uint32_t g_esp8266_tcp_rx_overflow = 0U;

/* ================= +IPD 数据解析状态 ================= */

typedef enum
{
    ESP8266_IPD_STATE_NORMAL = 0,
    ESP8266_IPD_STATE_PREFIX,
    ESP8266_IPD_STATE_LENGTH,
    ESP8266_IPD_STATE_PAYLOAD
} ESP8266_IPD_State;

static ESP8266_IPD_State esp8266_ipd_state =
    ESP8266_IPD_STATE_NORMAL;

/* +IPD 数据长度 */
static uint32_t esp8266_ipd_length = 0U;

/* 当前已经接收的数据长度 */
static uint32_t esp8266_ipd_received = 0U;

/* +IPD 前缀 */
static const char esp8266_ipd_prefix[] = "+IPD,";

/* 暂存尚未确认是否为 +IPD 的前缀字符 */
static uint8_t esp8266_ipd_prefix_buffer[
    sizeof(esp8266_ipd_prefix) - 1U
];

static uint8_t esp8266_ipd_prefix_buffer_len = 0U;

/* 暂存完整的 +IPD 头部，用于异常格式回退 */
static uint8_t esp8266_ipd_header_buffer[16];
static uint8_t esp8266_ipd_header_len = 0U;

/*
 * 向 TCP 独立环形缓冲区写入一个字节。
 * 后续由 +IPD 解析器调用。
 */
static void ESP8266_TcpWriteByte(uint8_t data)
{
    uint16_t next;

    next = (uint16_t)(
        (esp8266_tcp_head + 1U) % ESP8266_TCP_RING_SIZE
    );

    if (next != esp8266_tcp_tail)
    {
        esp8266_tcp_ring[esp8266_tcp_head] = data;
        esp8266_tcp_head = next;
    }
    else
    {
        /* 缓冲区已满，记录溢出 */
        g_esp8266_tcp_rx_overflow++;
    }
}

/*
 * 解析 +IPD 头部中的数据长度。
 * 例如 +IPD,32: 中的 32。
 *
 * 返回：
 * 1：长度解析完成
 * 0：仍在接收长度数字
 * 2：数据格式错误
 */
static uint8_t ESP8266_IPD_ParseLength(
    uint8_t data,
    uint32_t *length)
{
    if (length == NULL)
    {
        return 2U;
    }

    /* 收到冒号，长度解析完成 */
    if (data == ':')
    {
        if (esp8266_ipd_length == 0U)
        {
            return 2U;
        }

        *length = esp8266_ipd_length;
        return 1U;
    }

    /* 只允许数字 */
    if (data < '0' || data > '9')
    {
        return 2U;
    }

    /* 防止长度计算溢出 */
    if (esp8266_ipd_length >
        (0xFFFFFFFFU - (uint32_t)(data - '0')) / 10U)
    {
        return 2U;
    }

    esp8266_ipd_length =
        esp8266_ipd_length * 10U + (uint32_t)(data - '0');

    /* 限制单包长度，避免异常头部导致长时间等待 */
    if (esp8266_ipd_length > 4096U)
    {
        return 2U;
    }

    return 0U;
}

/*
 * 接收 TCP Payload。
 * 按照 +IPD 头部声明的长度接收，不进行字符串处理。
 */
static void ESP8266_IPD_ProcessPayload(uint8_t data)
{
    if (esp8266_ipd_received < esp8266_ipd_length)
    {
        ESP8266_TcpWriteByte(data);

        esp8266_ipd_received++;
    }

    /* 当前 TCP 数据包接收完成 */
    if (esp8266_ipd_received >= esp8266_ipd_length)
    {
        esp8266_ipd_state = ESP8266_IPD_STATE_NORMAL;

        esp8266_ipd_length = 0U;
        esp8266_ipd_received = 0U;
    }
}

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

/*
 * 串口事件轨迹用于定位 CIPSEND 失败时的先后关系。
 * 环形数组避免失败现场因固定字符串截断而丢失关键事件。
 */
volatile uint32_t g_esp8266_event_trace_sequence = 0U;
volatile uint8_t
    g_esp8266_event_trace_code[ESP8266_EVENT_TRACE_DEPTH] = {0U};
volatile uint32_t
    g_esp8266_event_trace_tick[ESP8266_EVENT_TRACE_DEPTH] = {0U};

volatile uint32_t g_esp8266_send_data_start_tick = 0U;
volatile uint32_t g_esp8266_send_data_done_tick = 0U;
volatile uint16_t g_esp8266_send_data_len = 0U;
volatile uint8_t g_esp8266_send_data_status = 0xFFU;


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

/* 追加一个带时间戳的事件码，并推进全局事件序号。 */
static void ESP8266_EventTraceAdd(uint8_t event_code)
{
    uint8_t index;

    index = (uint8_t)(
        g_esp8266_event_trace_sequence %
        ESP8266_EVENT_TRACE_DEPTH
    );

    g_esp8266_event_trace_code[index] = event_code;
    g_esp8266_event_trace_tick[index] = HAL_GetTick();

    g_esp8266_event_trace_sequence++;
}

/* 新 AT 命令开始时清除上一轮事件，保证现场只对应本条命令。 */
static void ESP8266_EventTraceClear(void)
{
    uint8_t i;

    for (i = 0U; i < ESP8266_EVENT_TRACE_DEPTH; i++)
    {
        g_esp8266_event_trace_code[i] = 0U;
        g_esp8266_event_trace_tick[i] = 0U;
    }

    g_esp8266_event_trace_sequence = 0U;
}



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

    ESP8266_EventTraceClear();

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
 * 处理普通 ESP8266 AT 文本数据。
 *
 * 包括：
 * 1. 保存原始串口接收记录
 * 2. 识别 Wi-Fi 和 TCP 异步事件
 * 3. 保存当前 AT 命令响应
 *
 * 返回：
 * 1：处理正常
 * 0：AT 响应缓冲区溢出
 */
static uint8_t ESP8266_AT_ProcessTextByte(uint8_t data)
{
    /* ================= 保存原始串口接收数据 ================= */

    if (g_esp8266_rx_log_len <
        (ESP8266_RX_LOG_SIZE - 1U))
    {
        g_esp8266_rx_log[g_esp8266_rx_log_len++] =
            (char)data;

        g_esp8266_rx_log[g_esp8266_rx_log_len] = '\0';
    }

    /* ================= 按完整行识别异步事件 ================= */

    if (esp8266_event_buffer_len <
        (sizeof(esp8266_event_buffer) - 1U))
    {
        esp8266_event_buffer[esp8266_event_buffer_len++] =
            (char)data;
    }
    else
    {
        esp8266_event_buffer_len = 0U;

        memset(
            esp8266_event_buffer,
            0,
            sizeof(esp8266_event_buffer)
        );
    }

    if (data == '\n')
    {
        esp8266_event_buffer[esp8266_event_buffer_len] = '\0';

        if (strstr(esp8266_event_buffer,
                   "WIFI CONNECTED") != NULL)
        {
            g_esp8266_wifi_connected = 1U;
        }

        if (strstr(esp8266_event_buffer,
                   "WIFI GOT IP") != NULL)
        {
            g_esp8266_wifi_got_ip = 1U;
        }

        if ((strcmp(esp8266_event_buffer, "CONNECT\r\n") == 0) ||
            (strcmp(esp8266_event_buffer, "CONNECT\n") == 0) ||
            (strstr(esp8266_event_buffer, ",CONNECT") != NULL) ||
            (strstr(esp8266_event_buffer, "ALREADY CONNECTED") != NULL))
        {
            g_esp8266_tcp_connected = 1U;
            g_esp8266_tcp_closed = 0U;
            ESP8266_EventTraceAdd(ESP8266_EVENT_TCP_CONNECT);
        }

        if (strstr(esp8266_event_buffer, "CLOSED") != NULL)
        {
            g_esp8266_tcp_connected = 0U;
            g_esp8266_tcp_closed = 1U;
            ESP8266_EventTraceAdd(ESP8266_EVENT_TCP_CLOSED);
        }

        if (strstr(esp8266_event_buffer, "Recv ") != NULL)
        {
            ESP8266_EventTraceAdd(ESP8266_EVENT_RECV_NOTICE);
        }

        if (strstr(esp8266_event_buffer, "SEND OK") != NULL)
        {
            ESP8266_EventTraceAdd(ESP8266_EVENT_SEND_OK);
        }

        if (strstr(esp8266_event_buffer, "SEND FAIL") != NULL)
        {
            ESP8266_EventTraceAdd(ESP8266_EVENT_SEND_FAIL);
        }

        if ((strstr(esp8266_event_buffer, "ERROR") != NULL) ||
            (strstr(esp8266_event_buffer, "CONNECT FAIL") != NULL))
        {
            ESP8266_EventTraceAdd(ESP8266_EVENT_ERROR);
        }

        if (strstr(esp8266_event_buffer,
                   "WIFI DISCONNECT") != NULL)
        {
            g_esp8266_wifi_connected = 0U;
            g_esp8266_wifi_got_ip = 0U;

            g_esp8266_tcp_connected = 0U;
            g_esp8266_tcp_closed = 1U;
            ESP8266_EventTraceAdd(ESP8266_EVENT_WIFI_DISCONNECT);
        }

        memset(
            esp8266_event_buffer,
            0,
            sizeof(esp8266_event_buffer)
        );

        esp8266_event_buffer_len = 0U;
    }

    /* ================= 保存 AT 命令响应 ================= */

    if (esp8266_at_result == ESP8266_AT_RESULT_WAITING)
    {
        if (esp8266_at_response_len <
            (ESP8266_AT_RESPONSE_SIZE - 1U))
        {
            esp8266_at_response[esp8266_at_response_len++] =
                (char)data;
        }
        else
        {
            esp8266_at_response[
                ESP8266_AT_RESPONSE_SIZE - 1U
            ] = '\0';

            esp8266_at_result =
                ESP8266_AT_RESULT_OVERFLOW;

            return 0U;
        }
    }

    return 1U;
}

/*
 * 将无法识别的 +IPD 头部交还普通 AT 文本处理。
 */
static uint8_t ESP8266_IPD_FlushHeader(void)
{
    uint8_t i;

    for (i = 0U; i < esp8266_ipd_header_len; i++)
    {
        if (ESP8266_AT_ProcessTextByte(
                esp8266_ipd_header_buffer[i]) == 0U)
        {
            esp8266_ipd_header_len = 0U;
            return 0U;
        }
    }

    esp8266_ipd_header_len = 0U;

    return 1U;
}

/*
 * 逐字节分离 AT 文本和 TCP Payload。
 *
 * NORMAL：普通文本
 * PREFIX：识别 +IPD,
 * LENGTH：解析数据长度
 * PAYLOAD：接收指定长度的二进制数据
 *
 * 返回 0：普通 AT 响应缓冲区溢出
 * 返回 1：处理正常
 */
static uint8_t ESP8266_IPD_ProcessByte(uint8_t data)
{
    uint8_t result;

    /* ================= 接收 TCP Payload ================= */

    if (esp8266_ipd_state == ESP8266_IPD_STATE_PAYLOAD)
    {
        ESP8266_IPD_ProcessPayload(data);
        return 1U;
    }

    /* ================= 解析 +IPD 数据长度 ================= */

    if (esp8266_ipd_state == ESP8266_IPD_STATE_LENGTH)
    {
        if (esp8266_ipd_header_len <
            sizeof(esp8266_ipd_header_buffer))
        {
            esp8266_ipd_header_buffer[
                esp8266_ipd_header_len++] = data;
        }
        else
        {
            /* 头部异常，恢复为普通文本 */
            if (ESP8266_IPD_FlushHeader() == 0U)
            {
                return 0U;
            }

            esp8266_ipd_state = ESP8266_IPD_STATE_NORMAL;
            esp8266_ipd_length = 0U;
            esp8266_ipd_received = 0U;

            return ESP8266_AT_ProcessTextByte(data);
        }

        result = ESP8266_IPD_ParseLength(
            data,
            &esp8266_ipd_length
        );

        if (result == 0U)
        {
            /* 长度还没有解析完成 */
            return 1U;
        }

        if (result == 1U)
        {
            /* 长度解析完成，开始接收 Payload */
            esp8266_ipd_state = ESP8266_IPD_STATE_PAYLOAD;
            esp8266_ipd_received = 0U;

            esp8266_ipd_header_len = 0U;

            return 1U;
        }

        /* 长度格式错误，恢复头部为普通文本 */
        esp8266_ipd_state = ESP8266_IPD_STATE_NORMAL;
        esp8266_ipd_length = 0U;
        esp8266_ipd_received = 0U;

        return ESP8266_IPD_FlushHeader();
    }

    /* ================= 识别 +IPD, 前缀 ================= */

    if (esp8266_ipd_state == ESP8266_IPD_STATE_PREFIX)
    {
        if (data == (uint8_t)esp8266_ipd_prefix[
                esp8266_ipd_prefix_buffer_len])
        {
            esp8266_ipd_prefix_buffer[
                esp8266_ipd_prefix_buffer_len++] = data;

            if (esp8266_ipd_prefix_buffer_len >=
                (sizeof(esp8266_ipd_prefix) - 1U))
            {
                /* 完整识别 +IPD, */
                memcpy(
                    esp8266_ipd_header_buffer,
                    esp8266_ipd_prefix,
                    sizeof(esp8266_ipd_prefix) - 1U
                );

                esp8266_ipd_header_len =
                    sizeof(esp8266_ipd_prefix) - 1U;

                esp8266_ipd_prefix_buffer_len = 0U;

                esp8266_ipd_length = 0U;
                esp8266_ipd_received = 0U;

                esp8266_ipd_state = ESP8266_IPD_STATE_LENGTH;
            }

            return 1U;
        }

        /*
         * 匹配失败：
         * 已暂存的字符交还普通 AT 文本处理。
         */
        {
            uint8_t i;

            for (i = 0U; i < esp8266_ipd_prefix_buffer_len; i++)
            {
                if (ESP8266_AT_ProcessTextByte(
                        esp8266_ipd_prefix_buffer[i]) == 0U)
                {
                    esp8266_ipd_prefix_buffer_len = 0U;
                    esp8266_ipd_state = ESP8266_IPD_STATE_NORMAL;
                    return 0U;
                }
            }
        }

        esp8266_ipd_prefix_buffer_len = 0U;
        esp8266_ipd_state = ESP8266_IPD_STATE_NORMAL;

        /*
         * 当前字符可能是另一个前缀的起始字符。
         */
        if (data == (uint8_t)esp8266_ipd_prefix[0])
        {
            esp8266_ipd_prefix_buffer[0] = data;
            esp8266_ipd_prefix_buffer_len = 1U;

            esp8266_ipd_state = ESP8266_IPD_STATE_PREFIX;

            return 1U;
        }

        return ESP8266_AT_ProcessTextByte(data);
    }

    /* ================= 普通文本状态 ================= */

    if (data == (uint8_t)esp8266_ipd_prefix[0])
    {
        esp8266_ipd_prefix_buffer[0] = data;
        esp8266_ipd_prefix_buffer_len = 1U;

        esp8266_ipd_state = ESP8266_IPD_STATE_PREFIX;

        return 1U;
    }

    return ESP8266_AT_ProcessTextByte(data);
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
            if (ESP8266_IPD_ProcessByte(rx_data[i]) == 0U)
            {
                return;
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
                ESP8266_EventTraceAdd(ESP8266_EVENT_CIPSEND_PROMPT);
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

    g_esp8266_send_data_start_tick = HAL_GetTick();
    g_esp8266_send_data_done_tick = 0U;
    g_esp8266_send_data_len = 0U;
    g_esp8266_send_data_status = (uint8_t)HAL_ERROR;

    /* 直接发送原始二进制数据，不添加 CRLF */
    status = HAL_UART_Transmit(
        &huart1,
        (uint8_t *)data,
        len,
        1000U
    );

    g_esp8266_send_data_done_tick = HAL_GetTick();
    g_esp8266_send_data_status = (uint8_t)status;

    if (status != HAL_OK)
    {
        g_esp8266_send_data_len = 0U;
        esp8266_at_result = ESP8266_AT_RESULT_SEND_ERROR;
        return status;
    }

    g_esp8266_send_data_len = len;

    return HAL_OK;
}

/* 初始化 DMA + IDLE 接收 */
HAL_StatusTypeDef ESP8266_Init(void)
{
    esp8266_dma_old_pos = 0;

    esp8266_ring_head = 0;
    esp8266_ring_tail = 0;

    /* 初始化 TCP 独立接收缓冲区 */
    esp8266_tcp_head = 0U;
    esp8266_tcp_tail = 0U;

    /* 初始化 +IPD 解析状态 */
    esp8266_ipd_state = ESP8266_IPD_STATE_NORMAL;
    esp8266_ipd_prefix_buffer_len = 0U;
    esp8266_ipd_header_len = 0U;
    esp8266_ipd_length = 0U;
    esp8266_ipd_received = 0U;

    g_esp8266_tcp_rx_overflow = 0U;

    g_esp8266_rx_count = 0;
    g_esp8266_rx_overflow = 0;
    g_esp8266_rx_error = 0;
    g_esp8266_uart_error_code = 0;
    g_esp8266_rx_recover_pending = 0;
    g_esp8266_rx_recover_count = 0;

    g_esp8266_event_trace_sequence = 0U;
    g_esp8266_send_data_start_tick = 0U;
    g_esp8266_send_data_done_tick = 0U;
    g_esp8266_send_data_len = 0U;
    g_esp8266_send_data_status = 0xFFU;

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

/* 查询 TCP 缓冲区中尚未读取的数据长度 */
uint16_t ESP8266_TcpAvailable(void)
{
    uint16_t head = esp8266_tcp_head;
    uint16_t tail = esp8266_tcp_tail;

    if (head >= tail)
    {
        return (uint16_t)(head - tail);
    }

    return (uint16_t)(
        ESP8266_TCP_RING_SIZE - tail + head
    );
}


/* 从 TCP 独立环形缓冲区读取数据 */
uint16_t ESP8266_TcpRead(uint8_t *data, uint16_t max_len)
{
    uint16_t count = 0U;

    if (data == NULL || max_len == 0U)
    {
        return 0U;
    }

    while ((count < max_len) &&
           (esp8266_tcp_tail != esp8266_tcp_head))
    {
        data[count++] = esp8266_tcp_ring[esp8266_tcp_tail];

        esp8266_tcp_tail++;

        if (esp8266_tcp_tail >= ESP8266_TCP_RING_SIZE)
        {
            esp8266_tcp_tail = 0U;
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
