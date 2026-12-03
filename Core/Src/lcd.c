/*******************************************************************************
 * Copyright (C) 深圳市全动电子技术有限公司 2018-2028
 * All rights reserved.
 *
 * 本程序只供学习使用，未经作者许可，不得用于其它任何用途。
 *
 * 原始驱动：QDtech TFT LCD Driver
 * 原始测试平台：STM32F407ZGT6
 *
 * 当前移植平台：STM32F407VET6
 * LCD控制器：ILI9341
 * 通信接口：SPI3（HAL库）
 * 显示分辨率：320 × 240
 *
 * 移植说明：
 * 1. 保留原始ILI9341初始化参数。
 * 2. 使用STM32 HAL库进行SPI和GPIO控制。
 * 3. LCD背光直接连接3.3V，不使用GPIO控制。
 * 4. LCD清屏使用缓冲区批量发送，提高传输效率。
 ******************************************************************************/

#include "lcd.h"
#include "main.h"
#include "spi.h"
#include "font.h"

#include <stdlib.h>
#include <stddef.h>

/*==============================================================================
 * 1. LCD全局变量
 *============================================================================*/

/* LCD设备参数 */
_lcd_dev lcddev;

/* 画笔颜色、背景颜色 */
uint16_t POINT_COLOR = BLACK;
uint16_t BACK_COLOR  = WHITE;


/*==============================================================================
 * 2. LCD内部函数声明
 *============================================================================*/

/* 以下函数仅在lcd.c内部使用，不对外提供接口 */
static void LCD_RESET(void);
static void LCD_WR_REG(uint8_t data);
static void LCD_SPI_WriteByte(uint8_t data);

static uint8_t LCD_GetMixedCharWidth(const LCD_CharTypeDef *ch);

static uint32_t LCD_GetMixedStringWidth(
    const LCD_CharTypeDef *str,
    uint16_t len,
    uint8_t char_spacing);

static void LCD_ShowMixedStringCore(
    uint16_t x,
    uint16_t y,
    const LCD_CharTypeDef *str,
    uint16_t len,
    uint8_t char_spacing,
    uint8_t line_spacing,
    uint16_t color,
    uint16_t bgcolor);


/*==============================================================================
 * 3. LCD底层GPIO控制
 *============================================================================*/

/**
 * @brief  LCD片选信号拉低
 */
static void LCD_CS_Low(void)
{
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port,
                      LCD_CS_Pin,
                      GPIO_PIN_RESET);
}

/**
 * @brief  LCD片选信号拉高
 */
static void LCD_CS_High(void)
{
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port,
                      LCD_CS_Pin,
                      GPIO_PIN_SET);
}

/**
 * @brief  LCD数据/命令选择
 * @param  state: 0表示命令，1表示数据
 */
static void LCD_DC_Write(uint8_t state)
{
    HAL_GPIO_WritePin(LCD_DC_GPIO_Port,
                      LCD_DC_Pin,
                      state ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * @brief  LCD硬件复位
 *
 * @note   先拉低RST，再拉高RST。
 *         两次延时用于保证LCD控制器完成硬件复位。
 */
static void LCD_RESET(void)
{
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port,
                      LCD_RST_Pin,
                      GPIO_PIN_RESET);

    HAL_Delay(100);

    HAL_GPIO_WritePin(LCD_RST_GPIO_Port,
                      LCD_RST_Pin,
                      GPIO_PIN_SET);

    HAL_Delay(50);
}


/*==============================================================================
 * 4. LCD底层SPI通信
 *============================================================================*/

/**
 * @brief  SPI3发送一个字节
 * @param  data: 待发送的数据
 *
 * @note   当前SPI3使用8位数据格式。
 *         LCD命令和数据均通过SPI3发送。
 */
static void LCD_SPI_WriteByte(uint8_t data)
{
    HAL_SPI_Transmit(&hspi3,
                     &data,
                     1,
                     HAL_MAX_DELAY);
}

/**
 * @brief  LCD写入8位命令
 * @param  data: 命令
 */
static void LCD_WR_REG(uint8_t data)
{
    LCD_CS_Low();

    LCD_DC_Write(0);

    LCD_SPI_WriteByte(data);

    LCD_CS_High();
}

/**
 * @brief  LCD写入8位数据
 * @param  data: 数据
 */
void LCD_WR_DATA(uint8_t data)
{
    LCD_CS_Low();

    LCD_DC_Write(1);

    LCD_SPI_WriteByte(data);

    LCD_CS_High();
}

/**
 * @brief  LCD写入16位RGB565数据
 * @param  Data: RGB565颜色数据
 *
 * @note   SPI采用8位数据格式，因此需要先发送高8位，
 *         再发送低8位。
 */
void Lcd_WriteData_16Bit(uint16_t Data)
{
    uint8_t data_buffer[2];

    data_buffer[0] = (uint8_t)(Data >> 8);
    data_buffer[1] = (uint8_t)(Data & 0xFF);

    LCD_CS_Low();

    LCD_DC_Write(1);

    HAL_SPI_Transmit(&hspi3,
                     data_buffer,
                     2,
                     HAL_MAX_DELAY);

    LCD_CS_High();
}


/*==============================================================================
 * 5. LCD寄存器及GRAM操作
 *============================================================================*/

/**
 * @brief  写LCD寄存器
 * @param  LCD_Reg: 寄存器地址
 * @param  LCD_RegValue: 寄存器数据
 *
 * @note   当前ILI9341相关配置使用8位寄存器数据。
 */
void LCD_WriteReg(uint8_t LCD_Reg, uint16_t LCD_RegValue)
{
    LCD_WR_REG(LCD_Reg);

    LCD_WR_DATA((uint8_t)LCD_RegValue);
}

/**
 * @brief  准备写入LCD显存GRAM
 */
void LCD_WriteRAM_Prepare(void)
{
    LCD_WR_REG((uint8_t)lcddev.wramcmd);
}

/**
 * @brief  设置LCD显示窗口
 * @param  xStar: 窗口起始X坐标
 * @param  yStar: 窗口起始Y坐标
 * @param  xEnd:  窗口结束X坐标
 * @param  yEnd:  窗口结束Y坐标
 *
 * @note   该函数使用LCD当前方向对应的setxcmd和setycmd。
 *         横屏逻辑坐标与底层地址映射的交换由上层绘图函数处理。
 */
void LCD_SetWindows(uint16_t xStar,
                    uint16_t yStar,
                    uint16_t xEnd,
                    uint16_t yEnd)
{
    /* 设置X坐标 */
    LCD_WR_REG((uint8_t)lcddev.setxcmd);

    LCD_WR_DATA((uint8_t)(xStar >> 8));
    LCD_WR_DATA((uint8_t)(xStar & 0xFF));

    LCD_WR_DATA((uint8_t)(xEnd >> 8));
    LCD_WR_DATA((uint8_t)(xEnd & 0xFF));

    /* 设置Y坐标 */
    LCD_WR_REG((uint8_t)lcddev.setycmd);

    LCD_WR_DATA((uint8_t)(yStar >> 8));
    LCD_WR_DATA((uint8_t)(yStar & 0xFF));

    LCD_WR_DATA((uint8_t)(yEnd >> 8));
    LCD_WR_DATA((uint8_t)(yEnd & 0xFF));

    /* 准备写入GRAM */
    LCD_WriteRAM_Prepare();
}

/**
 * @brief  设置LCD光标位置
 * @param  Xpos: X坐标
 * @param  Ypos: Y坐标
 */
void LCD_SetCursor(uint16_t Xpos, uint16_t Ypos)
{
    LCD_SetWindows(Xpos, Ypos, Xpos, Ypos);
}


/*==============================================================================
 * 6. LCD基础绘图功能
 *============================================================================*/

/**
 * @brief  在横屏逻辑坐标下绘制一个像素点
 *
 * @param  x: 横屏逻辑X坐标，范围0~319
 * @param  y: 横屏逻辑Y坐标，范围0~239
 *
 * @note   当前已经实机验证的横屏模式下，
 *         底层LCD窗口地址映射存在X/Y轴交换。
 *         因此在绘图入口处进行坐标转换。
 */
void LCD_DrawPoint(uint16_t x, uint16_t y)
{
    /* 按照横屏逻辑坐标进行越界检查 */
    if ((x >= LCD_W) || (y >= LCD_H))
    {
        return;
    }

    /* 交换底层地址坐标 */
    LCD_SetCursor(y, x);

    /* 写入当前画笔颜色 */
    Lcd_WriteData_16Bit(POINT_COLOR);
}

/**
 * @brief  使用Bresenham算法绘制直线
 * @param  x1: 起点X坐标
 * @param  y1: 起点Y坐标
 * @param  x2: 终点X坐标
 * @param  y2: 终点Y坐标
 */
void LCD_DrawLine(uint16_t x1, uint16_t y1,
                  uint16_t x2, uint16_t y2)
{
    int32_t dx;
    int32_t dy;
    int32_t sx;
    int32_t sy;
    int32_t err;
    int32_t e2;

    int32_t x = x1;
    int32_t y = y1;

    dx = abs((int32_t)x2 - (int32_t)x1);
    dy = abs((int32_t)y2 - (int32_t)y1);

    sx = (x1 < x2) ? 1 : -1;
    sy = (y1 < y2) ? 1 : -1;

    err = dx - dy;

    while (1)
    {
        LCD_DrawPoint((uint16_t)x, (uint16_t)y);

        /* 到达终点 */
        if ((x == x2) && (y == y2))
        {
            break;
        }

        e2 = 2 * err;

        if (e2 > -dy)
        {
            err -= dy;
            x += sx;
        }

        if (e2 < dx)
        {
            err += dx;
            y += sy;
        }
    }
}

/**
 * @brief  绘制空心矩形
 * @param  x1 左上角X
 * @param  y1 左上角Y
 * @param  x2 右下角X
 * @param  y2 右下角Y
 */
void LCD_DrawRectangle(uint16_t x1, uint16_t y1,
                       uint16_t x2, uint16_t y2)
{
    uint16_t temp;

    /* 保证坐标顺序正确 */
    if (x1 > x2)
    {
        temp = x1;
        x1 = x2;
        x2 = temp;
    }

    if (y1 > y2)
    {
        temp = y1;
        y1 = y2;
        y2 = temp;
    }

    /* 绘制四条边 */
    LCD_DrawLine(x1, y1, x2, y1);
    LCD_DrawLine(x1, y2, x2, y2);
    LCD_DrawLine(x1, y1, x1, y2);
    LCD_DrawLine(x2, y1, x2, y2);
}

/**
 * @brief  绘制空心圆
 * @param  x 圆心X坐标
 * @param  y 圆心Y坐标
 * @param  radius 半径
 *
 * @note   使用中点圆算法的整数形式。
 */
void LCD_DrawCircle(uint16_t x, uint16_t y,
                    uint16_t radius)
{
    int32_t a = 0;
    int32_t b = radius;
    int32_t d = 3 - 2 * (int32_t)radius;

    while (a <= b)
    {
        LCD_DrawPoint(x + a, y + b);
        LCD_DrawPoint(x - a, y + b);

        LCD_DrawPoint(x + a, y - b);
        LCD_DrawPoint(x - a, y - b);

        LCD_DrawPoint(x + b, y + a);
        LCD_DrawPoint(x - b, y + a);

        LCD_DrawPoint(x + b, y - a);
        LCD_DrawPoint(x - b, y - a);

        if (d < 0)
        {
            d = d + 4 * a + 6;
        }
        else
        {
            d = d + 4 * (a - b) + 10;
            b--;
        }

        a++;
    }
}

/**
 * @brief  填充矩形区域
 * @param  x1 左上角X
 * @param  y1 左上角Y
 * @param  x2 右下角X
 * @param  y2 右下角Y
 * @param  color 填充颜色
 *
 * @note   使用512字节缓冲区，每次最多发送256个RGB565像素。
 */
void LCD_Fill(uint16_t x1, uint16_t y1,
              uint16_t x2, uint16_t y2,
              uint16_t color)
{
    uint16_t temp;
    uint32_t total_pixels;
    uint32_t pixels;
    uint32_t bytes;
    uint32_t i;

    uint8_t buffer[512];

    /* 坐标排序 */
    if (x1 > x2)
    {
        temp = x1;
        x1 = x2;
        x2 = temp;
    }

    if (y1 > y2)
    {
        temp = y1;
        y1 = y2;
        y2 = temp;
    }

    /* 越界检查 */
    if ((x1 >= LCD_W) || (y1 >= LCD_H))
    {
        return;
    }

    /* 将超出屏幕的结束坐标限制在有效范围内 */
    if (x2 >= LCD_W) x2 = LCD_W - 1;
    if (y2 >= LCD_H) y2 = LCD_H - 1;

    /* 填充RGB565数据 */
    for (i = 0; i < sizeof(buffer); i += 2)
    {
        buffer[i]     = (uint8_t)(color >> 8);
        buffer[i + 1] = (uint8_t)(color & 0xFF);
    }

    /*
     * 注意：
     * 当前横屏模式下逻辑X/Y地址需要交换。
     * 该坐标交换方式已经经过实机验证，不要随意修改。
     */
    LCD_SetWindows(y1, x1, y2, x2);

    total_pixels = (uint32_t)(x2 - x1 + 1) *
                   (uint32_t)(y2 - y1 + 1);

    LCD_CS_Low();
    LCD_DC_Write(1);

    while (total_pixels > 0)
    {
        pixels = (total_pixels > 256) ? 256 : total_pixels;
        bytes = pixels * 2;

        HAL_SPI_Transmit(&hspi3,
                         buffer,
                         (uint16_t)bytes,
                         HAL_MAX_DELAY);

        total_pixels -= pixels;
    }

    LCD_CS_High();
}

/**
 * @brief 连续写入 RGB565 像素数据
 *
 * LVGL 将颜色数据按 RGB565、行优先顺序传入。
 * ILI9341 使用 8 位 SPI，因此需要将每个像素拆成高低两个字节发送。
 */
void LCD_WriteRGB565Buffer(uint16_t x1, uint16_t y1,
                           uint16_t x2, uint16_t y2,
                           const uint16_t *pixels)
{
    uint32_t pixel_count;
    uint32_t i;
    uint16_t tx_count;
    uint8_t tx_buf[512];

    /* 参数检查 */
    if (pixels == NULL)
    {
        return;
    }

    if (x1 > x2 || y1 > y2)
    {
        return;
    }

    if (x2 >= LCD_W || y2 >= LCD_H)
    {
        return;
    }

    /* 计算总像素数量 */
    pixel_count = (uint32_t)(x2 - x1 + 1) *
                  (uint32_t)(y2 - y1 + 1);

    /* 设置显示窗口：沿用现有横屏坐标映射 */
    LCD_SetWindows(y1, x1, y2, x2);

    /* 开始连续发送像素数据 */
    LCD_CS_Low();
    LCD_DC_Write(1);

    while (pixel_count > 0)
    {
        tx_count = (pixel_count > 256U) ? 256U : (uint16_t)pixel_count;

        for (i = 0; i < tx_count; i++)
        {
            tx_buf[i * 2U]     = (uint8_t)(*pixels >> 8);
            tx_buf[i * 2U + 1U] = (uint8_t)(*pixels & 0xFF);
            pixels++;
        }

        HAL_SPI_Transmit(&hspi3, tx_buf, tx_count * 2U, HAL_MAX_DELAY);

        pixel_count -= tx_count;
    }

    LCD_CS_High();
}

/*==============================================================================
 * 7. ASCII字符及数字显示
 *============================================================================*/

/**
 * @brief  显示一个8x16 ASCII字符
 * @param  x,y      起始坐标
 * @param  chr      ASCII字符
 * @param  color    字体颜色
 * @param  bgcolor  背景颜色
 *
 * @note   当前使用asc2_1608字库。
 *         字模位序为低位在前，使用0x01 << col读取。
 */
void LCD_ShowChar(uint16_t x, uint16_t y, char chr,
                  uint16_t color, uint16_t bgcolor)
{
    uint8_t row;
    uint8_t col;
    uint8_t temp;
    uint16_t old_color;

    /* 只支持可打印ASCII字符32~126 */
    if (chr < 32 || chr > 126)
    {
        return;
    }

    /* 检查屏幕边界 */
    if (x > LCD_W - 8 || y > LCD_H - 16)
    {
        return;
    }

    /* 保存原画笔颜色 */
    old_color = POINT_COLOR;

    /* 获取当前字符的字模 */
    for (row = 0; row < 16; row++)
    {
        temp = asc2_1608[(uint8_t)chr - 32][row];

        for (col = 0; col < 8; col++)
        {
            if (temp & (0x01 << col))
            {
                POINT_COLOR = color;
            }
            else
            {
                POINT_COLOR = bgcolor;
            }

            LCD_DrawPoint(x + col, y + row);
        }
    }

    /* 恢复原画笔颜色 */
    POINT_COLOR = old_color;
}

/**
 * @brief  显示固定长度整数，不足位数前面补0
 * @param  x       起始X坐标
 * @param  y       起始Y坐标
 * @param  num     要显示的整数
 * @param  len     显示位数
 * @param  color   字体颜色
 * @param  bgcolor 背景颜色
 */
void LCD_ShowNum(uint16_t x, uint16_t y, uint32_t num,
                 uint8_t len, uint16_t color, uint16_t bgcolor)
{
    uint8_t i;
    uint32_t divisor = 1;

    if (len == 0 || len > 10)
    {
        return;
    }

    /* 计算最高位对应的除数 */
    for (i = 1; i < len; i++)
    {
        divisor *= 10;
    }

    /* 从高位到低位依次显示 */
    for (i = 0; i < len; i++)
    {
        uint8_t digit = (num / divisor) % 10;

        LCD_ShowChar(x + i * 8, y,
                     (char)('0' + digit),
                     color, bgcolor);

        divisor /= 10;
    }
}

/**
 * @brief  显示浮点数，支持正负数
 * @param  x       起始X坐标
 * @param  y       起始Y坐标
 * @param  num     要显示的浮点数
 * @param  int_len 整数部分显示位数，不足补零
 * @param  dec_len 小数部分显示位数
 * @param  color   字体颜色
 * @param  bgcolor 背景颜色
 *
 * @note   调用时应确保num是有效的有限数值，
 *         且整数部分能够放入int_len指定的显示位数。
 */
void LCD_ShowFloat(uint16_t x, uint16_t y, float num,
                   uint8_t int_len, uint8_t dec_len,
                   uint16_t color, uint16_t bgcolor)
{
    uint32_t int_part;
    uint32_t dec_part;
    uint32_t scale = 1;
    uint8_t i;
    uint16_t pos = x;
    uint8_t negative = 0;

    /* 参数检查 */
    if (int_len == 0 || int_len > 9 || dec_len > 6)
    {
        return;
    }

    /* 判断正负 */
    if (num < 0)
    {
        negative = 1;
        num = -num;
    }

    /* 计算小数倍数 */
    for (i = 0; i < dec_len; i++)
    {
        scale *= 10;
    }

    /* 分离整数和小数部分 */
    int_part = (uint32_t)num;
    dec_part = (uint32_t)((num - int_part) * scale + 0.5f);

    /* 小数进位处理 */
    if (dec_part >= scale)
    {
        int_part++;
        dec_part = 0;
    }

    /* 显示负号 */
    if (negative)
    {
        LCD_ShowChar(pos, y, '-', color, bgcolor);
        pos += 8;
    }

    /* 显示整数部分 */
    LCD_ShowNum(pos, y, int_part, int_len, color, bgcolor);
    pos += int_len * 8;

    /* 显示小数点 */
    LCD_ShowChar(pos, y, '.', color, bgcolor);
    pos += 8;

    /* 显示小数部分 */
    if (dec_len > 0)
    {
        LCD_ShowNum(pos, y, dec_part, dec_len, color, bgcolor);
    }
}


/*==============================================================================
 * 8. 中文字符显示
 *============================================================================*/

/**
 * @brief  显示16x16汉字
 * @param  x       起始坐标
 * @param  y       起始坐标
 * @param  font    汉字字模数组指针
 * @param  color   字体颜色
 * @param  bgcolor 背景颜色
 *
 * @note   当前字模格式：
 *         PCtoLCD2002阳码、顺向、高位在前。
 *         每行16个像素，占用2字节。
 */
void LCD_ShowChinese(uint16_t x, uint16_t y,
                     const unsigned char *font,
                     uint16_t color, uint16_t bgcolor)
{
    uint8_t row;
    uint8_t col;
    uint8_t temp;
    uint16_t old_color;

    /* 检查字模指针 */
    if (font == NULL)
    {
        return;
    }

    /* 检查屏幕边界 */
    if (x > LCD_W - 16 || y > LCD_H - 16)
    {
        return;
    }

    old_color = POINT_COLOR;

    /* 逐行读取16x16字模 */
    for (row = 0; row < 16; row++)
    {
        for (col = 0; col < 16; col++)
        {
            /* 每行2字节，每字节8个像素 */
            temp = font[row * 2 + col / 8];

            /* 高位在前 */
            if (temp & (0x80 >> (col % 8)))
            {
                POINT_COLOR = color;
            }
            else
            {
                POINT_COLOR = bgcolor;
            }

            LCD_DrawPoint(x + col, y + row);
        }
    }

    POINT_COLOR = old_color;
}

/**
 * @brief  连续显示多个16x16汉字
 * @param  x,y      起始坐标
 * @param  str      汉字索引数组
 * @param  len      汉字数量
 * @param  color    字体颜色
 * @param  bgcolor  背景颜色
 *
 * @note   HZ_GB16当前包含26个汉字，索引范围0~25。
 */
void LCD_ShowChineseString(uint16_t x, uint16_t y,
                           const uint8_t *str, uint16_t len,
                           uint16_t color, uint16_t bgcolor)
{
    uint16_t i;

    if (str == NULL)
    {
        return;
    }

    for (i = 0; i < len; i++)
    {
        /* 无效索引跳过，保留原本字符位置 */
        if (str[i] >= 26)
        {
            continue;
        }

        LCD_ShowChinese(x + i * 16, y,
                        HZ_GB16[str[i]],
                        color, bgcolor);
    }
}


/*==============================================================================
 * 9. 中英文混合字符串显示
 *============================================================================*/

/**
 * @brief  获取单个混合字符的显示宽度
 * @param  ch 字符信息
 * @return 8：有效ASCII字符
 *         16：有效汉字
 *         0：无效字符
 *
 * @note   这里统一判断字符是否合法。
 *         字符宽度计算和实际绘制必须使用相同的判断规则，
 *         避免居中、右对齐时计算宽度不准确。
 */
static uint8_t LCD_GetMixedCharWidth(const LCD_CharTypeDef *ch)
{
    if (ch == NULL)
    {
        return 0;
    }

    /* ASCII字符必须处于可打印范围 */
    if (ch->type == LCD_CHAR_ASCII)
    {
        if (ch->value >= 32 && ch->value <= 126)
        {
            return 8;
        }
    }

    /* 当前汉字字库索引范围为0~25 */
    else if (ch->type == LCD_CHAR_CHINESE)
    {
        if (ch->value < 26)
        {
            return 16;
        }
    }

    /* 未知类型或无效字符 */
    return 0;
}

/**
 * @brief  计算混合字符串的实际显示宽度
 * @param  str          混合字符数组
 * @param  len          字符数量
 * @param  char_spacing 字符间距
 * @return 字符串实际显示宽度
 *
 * @note   只计算有效字符。
 *         字符间距只计算有效字符之间的间距，
 *         不计算最后一个字符之后的空白。
 */
static uint32_t LCD_GetMixedStringWidth(
    const LCD_CharTypeDef *str,
    uint16_t len,
    uint8_t char_spacing)
{
    uint16_t i;
    uint16_t valid_count = 0;
    uint32_t total_width = 0;
    uint8_t char_width;

    if (str == NULL)
    {
        return 0;
    }

    for (i = 0; i < len; i++)
    {
        char_width = LCD_GetMixedCharWidth(&str[i]);

        /* 跳过无效字符 */
        if (char_width == 0)
        {
            continue;
        }

        total_width += char_width;
        valid_count++;
    }

    /* 只计算有效字符之间的间距 */
    if (valid_count > 1)
    {
        total_width += (uint32_t)(valid_count - 1) * char_spacing;
    }

    return total_width;
}

/**
 * @brief  中英文混合字符串通用绘制函数
 *
 * @param  x             起始X坐标
 * @param  y             起始Y坐标
 * @param  str           混合字符数组
 * @param  len           字符数量
 * @param  char_spacing  字符间距
 * @param  line_spacing  行间距
 * @param  color         字体颜色
 * @param  bgcolor       背景颜色
 *
 * @note
 * 1. ASCII字符宽度为8像素。
 * 2. 汉字宽度为16像素。
 * 3. 支持自动换行。
 * 4. 支持设置字符间距和行间距。
 * 5. 无效字符直接跳过。
 *
 * @note   内部坐标使用uint32_t，避免坐标累加时发生uint16_t溢出。
 */
static void LCD_ShowMixedStringCore(
    uint16_t x,
    uint16_t y,
    const LCD_CharTypeDef *str,
    uint16_t len,
    uint8_t char_spacing,
    uint8_t line_spacing,
    uint16_t color,
    uint16_t bgcolor)
{
    uint16_t i;

    uint32_t current_x = x;
    uint32_t current_y = y;

    uint32_t line_height = 16u + line_spacing;

    uint8_t char_width;

    if (str == NULL || len == 0)
    {
        return;
    }

    /* 起始位置已经在屏幕外，无需绘制 */
    if (x >= LCD_W || y >= LCD_H)
    {
        return;
    }

    for (i = 0; i < len; i++)
    {
        /* 统一获取字符宽度，同时完成字符有效性检查 */
        char_width = LCD_GetMixedCharWidth(&str[i]);

        if (char_width == 0)
        {
            continue;
        }

        /* 当前字符放不下时，移动到下一行 */
        if (current_x + char_width > LCD_W)
        {
            current_x = x;
            current_y += line_height;
        }

        /*
         * 如果回到起始X坐标后仍然放不下，
         * 说明该字符无法在当前显示区域内绘制。
         */
        if (current_x + char_width > LCD_W)
        {
            break;
        }

        /* 检查当前行是否超出屏幕下边界 */
        if (current_y + 16u > LCD_H)
        {
            break;
        }

        /* 根据字符类型调用对应的显示函数 */
        if (str[i].type == LCD_CHAR_ASCII)
        {
            LCD_ShowChar((uint16_t)current_x,
                         (uint16_t)current_y,
                         (char)str[i].value,
                         color,
                         bgcolor);
        }
        else if (str[i].type == LCD_CHAR_CHINESE)
        {
            LCD_ShowChinese((uint16_t)current_x,
                            (uint16_t)current_y,
                            HZ_GB16[str[i].value],
                            color,
                            bgcolor);
        }

        /* 更新下一个字符的起始位置 */
        current_x += char_width + char_spacing;
    }
}

/**
 * @brief  中英文混合显示，支持自动换行
 *
 * @param  x,y      起始坐标
 * @param  str      混合字符数组
 * @param  len      字符数量
 * @param  color    字体颜色
 * @param  bgcolor  背景颜色
 *
 * @note   默认字符间距为0，行间距为0。
 */
void LCD_ShowMixedString(uint16_t x, uint16_t y,
                         const LCD_CharTypeDef *str,
                         uint16_t len,
                         uint16_t color,
                         uint16_t bgcolor)
{
    LCD_ShowMixedStringCore(x, y,
                            str, len,
                            0, 0,
                            color, bgcolor);
}

/**
 * @brief  中英文混合显示扩展接口
 *
 * @param  x             起始X坐标
 * @param  y             起始Y坐标
 * @param  str           混合字符数组
 * @param  len           字符数量
 * @param  char_spacing  字符间距
 * @param  line_spacing  行间距
 * @param  color         字体颜色
 * @param  bgcolor       背景颜色
 */
void LCD_ShowMixedStringEx(uint16_t x, uint16_t y,
                           const LCD_CharTypeDef *str,
                           uint16_t len,
                           uint8_t char_spacing,
                           uint8_t line_spacing,
                           uint16_t color,
                           uint16_t bgcolor)
{
    LCD_ShowMixedStringCore(x, y,
                            str, len,
                            char_spacing, line_spacing,
                            color, bgcolor);
}

/**
 * @brief  中英文混合字符串居中显示
 *
 * @param  center_x      居中参考点X坐标
 * @param  y             起始Y坐标
 * @param  str           混合字符数组
 * @param  len           字符数量
 * @param  char_spacing  字符间距
 * @param  color         字体颜色
 * @param  bgcolor       背景颜色
 *
 * @note   先计算有效字符的总宽度，再计算起始X坐标。
 */
void LCD_ShowMixedStringCenter(uint16_t center_x, uint16_t y,
                               const LCD_CharTypeDef *str,
                               uint16_t len,
                               uint8_t char_spacing,
                               uint16_t color,
                               uint16_t bgcolor)
{
    uint32_t total_width;
    uint32_t start_x;

    if (str == NULL || len == 0)
    {
        return;
    }

    /* 计算字符串实际宽度 */
    total_width = LCD_GetMixedStringWidth(str, len, char_spacing);

    if (total_width == 0)
    {
        return;
    }

    /* 计算居中起始坐标 */
    if (total_width >= LCD_W)
    {
        start_x = 0;
    }
    else if ((uint32_t)center_x >= total_width / 2)
    {
        start_x = (uint32_t)center_x - total_width / 2;
    }
    else
    {
        start_x = 0;
    }

    /* 起始位置超出屏幕时不绘制 */
    if (start_x >= LCD_W)
    {
        return;
    }

    /* 使用统一绘制函数 */
    LCD_ShowMixedStringCore((uint16_t)start_x, y,
                            str, len,
                            char_spacing, 0,
                            color, bgcolor);
}

/**
 * @brief  中英文混合字符串右对齐显示
 *
 * @param  right_x       右侧参考坐标
 * @param  y             起始Y坐标
 * @param  str           混合字符数组
 * @param  len           字符数量
 * @param  char_spacing  字符间距
 * @param  color         字体颜色
 * @param  bgcolor       背景颜色
 *
 * @note   right_x表示字符串右侧参考位置。
 */
void LCD_ShowMixedStringRight(uint16_t right_x, uint16_t y,
                              const LCD_CharTypeDef *str,
                              uint16_t len,
                              uint8_t char_spacing,
                              uint16_t color,
                              uint16_t bgcolor)
{
    uint32_t total_width;
    uint32_t start_x;

    if (str == NULL || len == 0)
    {
        return;
    }

    /* 计算字符串实际宽度 */
    total_width = LCD_GetMixedStringWidth(str, len, char_spacing);

    if (total_width == 0)
    {
        return;
    }

    /* 计算右对齐起始坐标 */
    if (total_width > right_x)
    {
        start_x = 0;
    }
    else
    {
        start_x = (uint32_t)right_x - total_width;
    }

    if (start_x >= LCD_W)
    {
        return;
    }

    /* 使用统一绘制函数 */
    LCD_ShowMixedStringCore((uint16_t)start_x, y,
                            str, len,
                            char_spacing, 0,
                            color, bgcolor);
}


/*==============================================================================
 * 10. ASCII字符串显示
 *============================================================================*/

/**
 * @brief  显示ASCII字符串
 * @param  x       起始X坐标
 * @param  y       起始Y坐标
 * @param  str     字符串指针
 * @param  color   字体颜色
 * @param  bgcolor 背景颜色
 *
 * @note   支持换行符'\n'。
 *         其他不可打印ASCII字符不显示。
 */
void LCD_ShowString(uint16_t x, uint16_t y, const char *str,
                    uint16_t color, uint16_t bgcolor)
{
    uint16_t start_x = x;

    if (str == NULL)
    {
        return;
    }

    while (*str != '\0')
    {
        /* 换行处理 */
        if (*str == '\n')
        {
            x = start_x;
            y += 16;
            str++;
            continue;
        }

        /* 只显示可打印ASCII字符 */
        if (*str >= 32 && *str <= 126)
        {
            /* 防止字符超出屏幕右边界 */
            if (x > LCD_W - 8)
            {
                x = start_x;
                y += 16;
            }

            /* 防止字符超出屏幕下边界 */
            if (y > LCD_H - 16)
            {
                return;
            }

            LCD_ShowChar(x, y, *str, color, bgcolor);

            x += 8;
        }

        str++;
    }
}


/*==============================================================================
 * 11. LCD清屏
 *============================================================================*/

/**
 * @brief  LCD全屏清屏
 * @param  Color: RGB565颜色
 *
 * @note
 * 1. 使用512字节缓冲区。
 * 2. 每次发送256个RGB565像素。
 * 3. 320 × 240分辨率共76800个像素。
 *
 * @note   横屏模式下lcddev.width和lcddev.height的赋值方式
 *         与逻辑显示宽高不同，因此这里保留原来的窗口设置方式。
 */
void LCD_Clear(uint16_t Color)
{
    uint32_t total_pixels;
    uint32_t pixels;
    uint32_t bytes;
    uint32_t i;

    uint8_t buffer[512];

    /* 检查LCD分辨率 */
    if ((lcddev.width == 0) || (lcddev.height == 0))
    {
        return;
    }

    /* 填充RGB565颜色数据 */
    for (i = 0; i < sizeof(buffer); i += 2)
    {
        buffer[i]     = (uint8_t)(Color >> 8);
        buffer[i + 1] = (uint8_t)(Color & 0xFF);
    }

    /* 设置全屏显示窗口 */
    LCD_SetWindows(0,
                   0,
                   lcddev.width - 1,
                   lcddev.height - 1);

    total_pixels = (uint32_t)lcddev.width * lcddev.height;

    /* 开始连续写入GRAM */
    LCD_CS_Low();

    LCD_DC_Write(1);

    while (total_pixels > 0)
    {
        /* 每次最多发送256个像素 */
        pixels = (total_pixels > 256) ? 256 : total_pixels;

        bytes = pixels * 2;

        HAL_SPI_Transmit(&hspi3,
                         buffer,
                         (uint16_t)bytes,
                         HAL_MAX_DELAY);

        total_pixels -= pixels;
    }

    LCD_CS_High();
}


/*==============================================================================
 * 12. LCD显示方向设置
 *============================================================================*/

/**
 * @brief  设置LCD显示方向
 * @param  direction:
 *         0：竖屏
 *         1：横屏
 *         2：竖屏反向
 *         3：横屏反向
 *
 * @note   当前项目使用direction=1。
 *         横屏配置0x68已经过实机验证，不要随意更改。
 */
void LCD_direction(uint8_t direction)
{
    lcddev.wramcmd = 0x2C;

    switch (direction)
    {
        case 0:
            /* 竖屏 */
            lcddev.width  = LCD_W;
            lcddev.height = LCD_H;

            lcddev.setxcmd = 0x2A;
            lcddev.setycmd = 0x2B;

            LCD_WriteReg(0x36, 0x08);
            break;

        case 1:
            /* 横屏 */
            lcddev.width  = LCD_H;
            lcddev.height = LCD_W;

            lcddev.setxcmd = 0x2B;
            lcddev.setycmd = 0x2A;

            LCD_WriteReg(0x36, 0x68);
            break;

        case 2:
            /* 竖屏反向 */
            lcddev.width  = LCD_W;
            lcddev.height = LCD_H;

            lcddev.setxcmd = 0x2A;
            lcddev.setycmd = 0x2B;

            LCD_WriteReg(0x36, 0xC8);
            break;

        case 3:
            /* 横屏反向 */
            lcddev.width  = LCD_H;
            lcddev.height = LCD_W;

            lcddev.setxcmd = 0x2B;
            lcddev.setycmd = 0x2A;

            LCD_WriteReg(0x36, 0xA8);
            break;

        default:
            /* 默认使用横屏 */
            lcddev.width  = LCD_H;
            lcddev.height = LCD_W;

            lcddev.setxcmd = 0x2B;
            lcddev.setycmd = 0x2A;

            LCD_WriteReg(0x36, 0x68);
            break;
    }
}


/*==============================================================================
 * 13. ILI9341初始化
 *============================================================================*/

/**
 * @brief  ILI9341 LCD初始化
 *
 * @note
 * 1. SPI3必须提前由MX_SPI3_Init()初始化。
 * 2. LCD GPIO必须提前由MX_GPIO_Init()初始化。
 * 3. LCD背光直接连接3.3V，无需软件控制。
 * 4. 初始化参数保留原始QDtech驱动配置。
 */
void LCD_Init(void)
{
    /* LCD硬件复位 */
    LCD_RESET();


    /************* ILI9341初始化序列 *************/

    LCD_WR_REG(0xCF);

    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0xD9);
    LCD_WR_DATA(0x30);


    LCD_WR_REG(0xED);

    LCD_WR_DATA(0x64);
    LCD_WR_DATA(0x03);
    LCD_WR_DATA(0x12);
    LCD_WR_DATA(0x81);


    LCD_WR_REG(0xE8);

    LCD_WR_DATA(0x85);
    LCD_WR_DATA(0x10);
    LCD_WR_DATA(0x7A);


    LCD_WR_REG(0xCB);

    LCD_WR_DATA(0x39);
    LCD_WR_DATA(0x2C);
    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x34);
    LCD_WR_DATA(0x02);


    LCD_WR_REG(0xF7);

    LCD_WR_DATA(0x20);


    LCD_WR_REG(0xEA);

    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x00);


    /* Power control */
    LCD_WR_REG(0xC0);

    LCD_WR_DATA(0x1B);


    LCD_WR_REG(0xC1);

    LCD_WR_DATA(0x12);


    /* VCM control */
    LCD_WR_REG(0xC5);

    LCD_WR_DATA(0x08);
    LCD_WR_DATA(0x26);


    LCD_WR_REG(0xC7);

    LCD_WR_DATA(0xB7);


    /* Memory Access Control */
    LCD_WR_REG(0x36);

    LCD_WR_DATA(0x08);


    /* Pixel Format: RGB565 */
    LCD_WR_REG(0x3A);

    LCD_WR_DATA(0x55);


    /* Frame Rate Control */
    LCD_WR_REG(0xB1);

    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x1A);


    /* Display Function Control */
    LCD_WR_REG(0xB6);

    LCD_WR_DATA(0x0A);
    LCD_WR_DATA(0xA2);


    /* 3Gamma Function Disable */
    LCD_WR_REG(0xF2);

    LCD_WR_DATA(0x00);


    /* Gamma curve selected */
    LCD_WR_REG(0x26);

    LCD_WR_DATA(0x01);


    /* Positive Gamma Correction */
    LCD_WR_REG(0xE0);

    LCD_WR_DATA(0x0F);
    LCD_WR_DATA(0x1D);
    LCD_WR_DATA(0x1A);
    LCD_WR_DATA(0x0A);
    LCD_WR_DATA(0x0D);
    LCD_WR_DATA(0x07);
    LCD_WR_DATA(0x49);
    LCD_WR_DATA(0x66);
    LCD_WR_DATA(0x3B);
    LCD_WR_DATA(0x07);
    LCD_WR_DATA(0x11);
    LCD_WR_DATA(0x01);
    LCD_WR_DATA(0x09);
    LCD_WR_DATA(0x05);
    LCD_WR_DATA(0x04);


    /* Negative Gamma Correction */
    LCD_WR_REG(0xE1);

    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x18);
    LCD_WR_DATA(0x1D);
    LCD_WR_DATA(0x02);
    LCD_WR_DATA(0x0F);
    LCD_WR_DATA(0x04);
    LCD_WR_DATA(0x36);
    LCD_WR_DATA(0x13);
    LCD_WR_DATA(0x4C);
    LCD_WR_DATA(0x07);
    LCD_WR_DATA(0x13);
    LCD_WR_DATA(0x0F);
    LCD_WR_DATA(0x2E);
    LCD_WR_DATA(0x2F);
    LCD_WR_DATA(0x05);


    /* 设置Y方向显示范围 */
    LCD_WR_REG(0x2B);

    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x01);
    LCD_WR_DATA(0x3F);


    /* 设置X方向显示范围 */
    LCD_WR_REG(0x2A);

    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0x00);
    LCD_WR_DATA(0xEF);


    /* Exit Sleep Mode */
    LCD_WR_REG(0x11);

    HAL_Delay(120);


    /* Display ON */
    LCD_WR_REG(0x29);


    /* 设置显示方向 */
    LCD_direction(USE_HORIZONTAL);


    /* 默认清屏为白色 */
    LCD_Clear(WHITE);
}
