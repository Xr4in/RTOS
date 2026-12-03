#ifndef __LCD_H
#define __LCD_H

#include <stdint.h>

/* =========================================================
 * LCD 屏幕配置
 * ========================================================= */

#define USE_HORIZONTAL  1

#define LCD_W           320
#define LCD_H           240

/* LCD 设备参数 */
typedef struct
{
    uint16_t width;
    uint16_t height;
    uint16_t id;
    uint8_t  dir;
    uint16_t wramcmd;
    uint16_t setxcmd;
    uint16_t setycmd;
} _lcd_dev;

extern _lcd_dev lcddev;

/* 默认画笔颜色和背景颜色 */
extern uint16_t POINT_COLOR;
extern uint16_t BACK_COLOR;


/* =========================================================
 * RGB565 颜色定义
 * ========================================================= */

/* 基础颜色 */
#define WHITE       0xFFFF
#define BLACK       0x0000
#define BLUE        0x001F
#define RED         0xF800
#define GREEN       0x07E0
#define CYAN        0x07FF
#define MAGENTA     0xF81F
#define YELLOW      0xFFE0

/* 扩展颜色 */
#define BRED        0xF81F
#define GRED        0xFFE0
#define GBLUE       0x07FF
#define BROWN       0xBC40
#define BRRED       0xFC07
#define GRAY        0x8430

/* GUI 颜色 */
#define DARKBLUE    0x01CF
#define LIGHTBLUE   0x7D7C
#define GRAYBLUE    0x5458
#define LIGHTGREEN  0x841F
#define LIGHTGRAY   0xEF5B
#define LGRAY       0xC618
#define LGRAYBLUE   0xA651
#define LBBLUE      0x2B12


/* =========================================================
 * LCD 底层驱动接口
 * ========================================================= */

void LCD_Init(void);
void LCD_Clear(uint16_t color);

void LCD_SetCursor(uint16_t Xpos, uint16_t Ypos);

void LCD_SetWindows(uint16_t xStar, uint16_t yStar,
                    uint16_t xEnd, uint16_t yEnd);

void LCD_WriteReg(uint8_t LCD_Reg, uint16_t LCD_RegValue);
void LCD_WR_DATA(uint8_t data);
void LCD_WriteRAM_Prepare(void);
void LCD_direction(uint8_t direction);
void Lcd_WriteData_16Bit(uint16_t Data);


/* =========================================================
 * 基础绘图接口
 * ========================================================= */

void LCD_DrawPoint(uint16_t x, uint16_t y);

void LCD_DrawLine(uint16_t x1, uint16_t y1,
                  uint16_t x2, uint16_t y2);

void LCD_DrawRectangle(uint16_t x1, uint16_t y1,
                       uint16_t x2, uint16_t y2);

void LCD_DrawCircle(uint16_t x, uint16_t y,
                    uint16_t radius);

void LCD_Fill(uint16_t x1, uint16_t y1,
              uint16_t x2, uint16_t y2,
              uint16_t color);


/* =========================================================
 * ASCII 字符显示
 * ========================================================= */

void LCD_ShowChar(uint16_t x, uint16_t y, char chr,
                  uint16_t color, uint16_t bgcolor);

void LCD_ShowString(uint16_t x, uint16_t y, const char *str,
                    uint16_t color, uint16_t bgcolor);

void LCD_ShowNum(uint16_t x, uint16_t y, uint32_t num,
                 uint8_t len, uint16_t color, uint16_t bgcolor);

void LCD_ShowFloat(uint16_t x, uint16_t y, float num,
                   uint8_t int_len, uint8_t dec_len,
                   uint16_t color, uint16_t bgcolor);


/* =========================================================
 * 中文字符显示
 * ========================================================= */

/* 单个 16x16 汉字 */
void LCD_ShowChinese(uint16_t x, uint16_t y,
                     const unsigned char *font,
                     uint16_t color, uint16_t bgcolor);

/* 汉字字模索引 */
#define HZ_WEN       0   /* 温 */
#define HZ_DU        1   /* 度 */
#define HZ_SHI       2   /* 湿 */
#define HZ_WANG      3   /* 网 */
#define HZ_LUO       4   /* 络 */
#define HZ_LIAN      5   /* 连 */
#define HZ_JIE       6   /* 接 */
#define HZ_DUAN      7   /* 断 */
#define HZ_KAI       8   /* 开 */
#define HZ_ZHENG     9   /* 正 */
#define HZ_CHANG     10  /* 常 */
#define HZ_YI        11  /* 异 */
#define HZ_YUN       12  /* 运 */
#define HZ_XING      13  /* 行 */
#define HZ_SHANG     14  /* 上 */
#define HZ_CHUAN     15  /* 传 */
#define HZ_CHENG     16  /* 成 */
#define HZ_GONG      17  /* 功 */
#define HZ_SHI_BAI   18  /* 失 */
#define HZ_BAI       19  /* 败 */
#define HZ_SHE       20  /* 设 */
#define HZ_ZHI       21  /* 置 */
#define HZ_FAN       22  /* 返 */
#define HZ_HUI       23  /* 回 */
#define HZ_QUE       24  /* 确 */
#define HZ_DING      25  /* 定 */

/* 26 个 16x16 汉字字模 */
extern const unsigned char HZ_GB16[26][32];

void LCD_ShowChineseString(uint16_t x, uint16_t y,
                           const uint8_t *str, uint16_t len,
                           uint16_t color, uint16_t bgcolor);


/* =========================================================
 * 中英文混合字符串显示
 * ========================================================= */

#define LCD_CHAR_ASCII    0
#define LCD_CHAR_CHINESE  1

typedef struct
{
    uint8_t type;
    uint8_t value;
} LCD_CharTypeDef;

/* 普通混合字符串：自动换行 */
void LCD_ShowMixedString(uint16_t x, uint16_t y,
                         const LCD_CharTypeDef *str,
                         uint16_t len,
                         uint16_t color,
                         uint16_t bgcolor);

/* 可设置字符间距和行间距 */
void LCD_ShowMixedStringEx(uint16_t x, uint16_t y,
                           const LCD_CharTypeDef *str,
                           uint16_t len,
                           uint8_t char_spacing,
                           uint8_t line_spacing,
                           uint16_t color,
                           uint16_t bgcolor);

/* 混合字符串居中显示 */
void LCD_ShowMixedStringCenter(uint16_t center_x, uint16_t y,
                               const LCD_CharTypeDef *str,
                               uint16_t len,
                               uint8_t char_spacing,
                               uint16_t color,
                               uint16_t bgcolor);

/* 混合字符串右对齐显示 */
void LCD_ShowMixedStringRight(uint16_t right_x, uint16_t y,
                              const LCD_CharTypeDef *str,
                              uint16_t len,
                              uint8_t char_spacing,
                              uint16_t color,
                              uint16_t bgcolor);

/**
 * @brief 连续写入 RGB565 像素数据
 * @param x1,y1 左上角坐标
 * @param x2,y2 右下角坐标（包含）
 * @param pixels 连续 RGB565 像素数组，按行排列
 */
void LCD_WriteRGB565Buffer(uint16_t x1, uint16_t y1,
                           uint16_t x2, uint16_t y2,
                           const uint16_t *pixels);

#endif /* __LCD_H */
