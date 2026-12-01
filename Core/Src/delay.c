
#include "delay.h"

/**
 * @brief 初始化 DWT 周期计数器
 * @note  必须在系统时钟配置完成后调用
 */
void Delay_Init(void)
{
    /* 使能 DWT 外设 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    /* 清零周期计数器 */
    DWT->CYCCNT = 0;

    /* 使能周期计数 */
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
 * @brief 微秒延时
 * @param us 延时时间，单位：微秒
 * @note  需要先调用 Delay_Init()
 */
void Delay_us(uint32_t us)
{
    uint32_t start;
    uint32_t ticks;

    if (us == 0)
        return;

    /* 根据当前系统时钟计算所需周期数 */
    ticks = (SystemCoreClock / 1000000U) * us;

    start = DWT->CYCCNT;

    /* 等待指定数量的 CPU 时钟周期 */
    while ((DWT->CYCCNT - start) < ticks);
}

/**
 * @brief 毫秒延时
 * @param ms 延时时间，单位：毫秒
 * @note  使用 HAL 库提供的延时函数
 */
void Delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}
