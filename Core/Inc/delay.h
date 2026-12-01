
#ifndef __DELAY_H
#define __DELAY_H

#include "main.h"

/* 初始化 DWT 延时模块，系统时钟配置完成后调用一次 */
void Delay_Init(void);

/* 微秒延时 */
void Delay_us(uint32_t us);

/* 毫秒延时 */
void Delay_ms(uint32_t ms);

#endif
