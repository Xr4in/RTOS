
#include "rs485.h"
#include "delay.h"
#include "usart.h"

/**
 * @brief RS485 初始化
 * @note 默认进入接收模式，并清除 USART2 残留错误状态
 */
void RS485_Init(void)
{
    huart2.ErrorCode = HAL_UART_ERROR_NONE;
    RS485_RX_MODE();
}

/**
 * @brief RS485 发送数据
 * @param data 数据缓冲区
 * @param length 发送长度
 * @param timeout 超时时间，单位 ms
 * @retval HAL_OK 数据已完整移出 USART2 并恢复接收模式
 * @retval HAL_ERROR 参数无效
 * @retval HAL_BUSY USART2 正在执行其他操作
 * @retval HAL_TIMEOUT 发送或等待 TC 超时
 * @note 当前接口为阻塞式，仅允许在单一任务或裸机主循环中调用
 */
HAL_StatusTypeDef RS485_Send(const uint8_t *data,
                             uint16_t length,
                             uint32_t timeout)
{
    HAL_StatusTypeDef status;

    if ((data == NULL) || (length == 0U) || (timeout == 0U))
    {
        return HAL_ERROR;
    }

    /*
     * EN 同时连接 DE 和 /RE，拉高后收发器需要短暂时间完成方向切换。
     * 使用 DWT 微秒延时避免高主频下空循环时间不确定。
     */
    RS485_TX_MODE();
    Delay_us(10);

    /*
     * HAL_UART_Transmit() 在返回 HAL_OK 前已经等待 TC，
     * 表示最后一位数据也已移出移位寄存器，此时才能释放 RS485 总线。
     */
    status = HAL_UART_Transmit(&huart2, data, length, timeout);

    /* 无论发送成功或失败都必须退出驱动态，避免长期占用 RS485 总线 */
    RS485_RX_MODE();

    return status;
}

/**
 * @brief RS485 接收数据
 * @param data 接收缓冲区
 * @param length 期望接收长度
 * @param timeout 超时时间，单位 ms
 */
HAL_StatusTypeDef RS485_Receive(uint8_t *data, uint16_t length, uint32_t timeout)
{
    if (data == NULL || length == 0)
    {
        return HAL_ERROR;
    }

    /* 确保处于接收模式 */
    RS485_RX_MODE();

    return HAL_UART_Receive(&huart2, data, length, timeout);
}
