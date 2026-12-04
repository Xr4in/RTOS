
#ifndef __RS485_H__
#define __RS485_H__

#include "main.h"

/*
 * RS485 硬件连接：
 * PA2/USART2_TX -> ZY-SP3485 RXD
 * PA3/USART2_RX <- ZY-SP3485 TXD
 * PB0           -> ZY-SP3485 EN（高电平发送，低电平接收）
 *
 * USART2 参数由 MX_USART2_UART_Init() 配置为 9600、8 数据位、
 * 无校验、1 停止位、无硬件流控。收发缓冲区均由调用者提供，
 * 驱动内部不缓存数据。
 *
 * 当前实现使用 HAL 阻塞收发，同一时刻只允许一个执行上下文操作
 * USART2、PB0 和 bus_buffer，禁止裸机主循环与中断并发调用；
 * 迁移到 FreeRTOS 后应由单一总线任务独占调度，或在完整收发事务
 * 外层加互斥锁。
 */

/* RS485 方向控制 */
#define RS485_TX_MODE() HAL_GPIO_WritePin(GPIOB, RS485_EN_Pin, GPIO_PIN_SET)
#define RS485_RX_MODE() HAL_GPIO_WritePin(GPIOB, RS485_EN_Pin, GPIO_PIN_RESET)

/* 初始化 RS485 */
void RS485_Init(void);

/*
 * 阻塞发送数据。
 * 返回值：HAL_OK 表示数据已完整移出 USART2；
 * HAL_ERROR 表示参数无效；HAL_BUSY 表示 USART2 忙；
 * HAL_TIMEOUT 表示等待 TXE 或 TC 超时。
 */
HAL_StatusTypeDef RS485_Send(const uint8_t *data,
                             uint16_t length,
                             uint32_t timeout);

/*
 * 阻塞接收数据。
 * 返回值：HAL_OK 表示收到指定长度；HAL_ERROR 表示参数无效；
 * HAL_BUSY 表示 USART2 忙；HAL_TIMEOUT 表示接收超时。
 */
HAL_StatusTypeDef RS485_Receive(uint8_t *data, uint16_t length, uint32_t timeout);

#endif
