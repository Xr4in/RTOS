
#ifndef __ESP8266_H
#define __ESP8266_H

#include "main.h"
#include <stdint.h>

/* 初始化 ESP8266 串口 DMA 接收 */
HAL_StatusTypeDef ESP8266_Init(void);
HAL_StatusTypeDef ESP8266_SendCommand(const char *command);/* 发送命令 */

/* 查询软件接收缓冲区中有多少字节 */
uint16_t ESP8266_Available(void);
/* 从软件接收缓冲区读取数据 */
uint16_t ESP8266_Read(uint8_t *data, uint16_t max_len);

/* TCP 数据独立接收接口 */
uint16_t ESP8266_TcpAvailable(void);
uint16_t ESP8266_TcpRead(uint8_t *data, uint16_t max_len);

/* TCP 接收缓冲区溢出计数 */
extern volatile uint32_t g_esp8266_tcp_rx_overflow;

/* 接收诊断变量，方便 Keil Watch 观察 */
extern volatile uint32_t g_esp8266_rx_count;
extern volatile uint32_t g_esp8266_rx_overflow;
extern volatile uint32_t g_esp8266_rx_error;
extern volatile uint32_t g_esp8266_uart_error_code;
extern volatile uint8_t g_esp8266_rx_recover_pending;
extern volatile uint32_t g_esp8266_rx_recover_count;

/*
 * ESP8266 串口事件时序诊断。
 *
 * 轨迹数组按序号对 8 取模循环保存，用于确认同一次 CIPSEND 中
 * Recv、SEND FAIL、CLOSED 等事件的实际接收顺序。序号和时间戳
 * 均来自解析任务收到完整事件行时的快照，不代表 TCP 链路关闭的
 * 物理时刻。
 */
#define ESP8266_EVENT_TRACE_DEPTH       8U

#define ESP8266_EVENT_CIPSEND_PROMPT    1U
#define ESP8266_EVENT_TCP_CONNECT       2U
#define ESP8266_EVENT_TCP_CLOSED        3U
#define ESP8266_EVENT_WIFI_DISCONNECT   4U
#define ESP8266_EVENT_RECV_NOTICE       5U
#define ESP8266_EVENT_SEND_OK           6U
#define ESP8266_EVENT_SEND_FAIL         7U
#define ESP8266_EVENT_ERROR             8U

extern volatile uint32_t g_esp8266_event_trace_sequence;
extern volatile uint8_t
    g_esp8266_event_trace_code[ESP8266_EVENT_TRACE_DEPTH];
extern volatile uint32_t
    g_esp8266_event_trace_tick[ESP8266_EVENT_TRACE_DEPTH];

/* 最近一次原始数据发送的边界时间、长度和 HAL 返回值。 */
extern volatile uint32_t g_esp8266_send_data_start_tick;
extern volatile uint32_t g_esp8266_send_data_done_tick;
extern volatile uint16_t g_esp8266_send_data_len;
extern volatile uint8_t g_esp8266_send_data_status;

/* ESP8266 Wi-Fi 异步事件标志 */
extern volatile uint8_t g_esp8266_wifi_connected;
extern volatile uint8_t g_esp8266_wifi_got_ip;
/* TCP 连接状态 */
extern volatile uint8_t g_esp8266_tcp_connected;
extern volatile uint8_t g_esp8266_tcp_closed;

void ESP8266_ProcessRecovery(void);

/* ================= ESP8266 AT 命令管理接口 ================= */

/* AT 命令执行结果 */
typedef enum
{
    ESP8266_AT_RESULT_IDLE = 0,
    ESP8266_AT_RESULT_WAITING,
    ESP8266_AT_RESULT_OK,
    ESP8266_AT_RESULT_ERROR,
    ESP8266_AT_RESULT_TIMEOUT,
    ESP8266_AT_RESULT_SEND_ERROR,
    ESP8266_AT_RESULT_OVERFLOW,

    /* ESP8266 返回 >，允许发送数据 */
    ESP8266_AT_RESULT_PROMPT,

    /* ESP8266 返回 SEND OK */
    ESP8266_AT_RESULT_SEND_OK

} ESP8266_AT_Result;

/* 启动一条 AT 命令，不等待响应 */
ESP8266_AT_Result ESP8266_AT_Start(
    const char *command,
    uint32_t timeout_ms
);

/* 在任务循环中反复调用，处理接收数据和超时 */
void ESP8266_AT_Process(void);

/* 获取当前 AT 命令执行状态 */
ESP8266_AT_Result ESP8266_AT_GetResult(void);

/* 获取本次命令收到的原始响应 */
const char *ESP8266_AT_GetResponse(void);

/* 在收到 > 提示符后，发送指定长度的原始数据 */
HAL_StatusTypeDef ESP8266_SendData(
    const uint8_t *data,
    uint16_t len
);

/* ESP8266 原始串口接收记录 */
extern volatile uint16_t g_esp8266_rx_log_len;
extern char g_esp8266_rx_log[512];

#endif
