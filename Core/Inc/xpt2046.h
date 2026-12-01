
#ifndef __XPT2046_H
#define __XPT2046_H

#include "main.h"

/* XPT2046 ADC 命令 */
#define XPT2046_CMD_RDX    0xD0
#define XPT2046_CMD_RDY    0x90

/* 初始化触摸屏通信引脚状态 */
void XPT2046_Init(void);

/* 读取指定通道的 12 位 ADC 原始值 */
uint16_t XPT2046_ReadAD(uint8_t cmd);

/* 读取 X、Y 两个方向的原始 ADC 值 */
void XPT2046_ReadXY(uint16_t *x, uint16_t *y);

void XPT2046_GetPoint(uint16_t *x, uint16_t *y);

void XPT2046_ReadXY_Filtered(uint16_t *x, uint16_t *y);

#endif
