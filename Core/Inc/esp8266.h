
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

/* 接收诊断变量，方便 Keil Watch 观察 */
extern volatile uint32_t g_esp8266_rx_count;
extern volatile uint32_t g_esp8266_rx_overflow;
extern volatile uint32_t g_esp8266_rx_error;
extern volatile uint32_t g_esp8266_uart_error_code;
extern volatile uint8_t g_esp8266_rx_recover_pending;
extern volatile uint32_t g_esp8266_rx_recover_count;

void ESP8266_ProcessRecovery(void);

#endif
