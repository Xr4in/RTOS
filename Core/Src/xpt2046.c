#include "xpt2046.h"
#include "delay.h"

/*==========================================================
 * 触摸状态管理
 *==========================================================*/
static XPT2046_State touch_state = TOUCH_RELEASE;

/* EXTI 捕获到的触摸按下事件 */
static volatile uint8_t touch_press_event = 0;

/* 最近一次有效触摸坐标 */
static uint16_t touch_x = 0;
static uint16_t touch_y = 0;

/*==========================================================
 * GPIO 模拟 SPI
 *==========================================================*/

/**
 * @brief 向 XPT2046 发送一个字节，MSB 优先
 */
static void XPT2046_WriteByte(uint8_t data)
{
    uint8_t i;

    for (i = 0; i < 8; i++)
    {
        /* 设置数据线 */
        if (data & 0x80)
        {
            HAL_GPIO_WritePin(TP_DIN_GPIO_Port,
                              TP_DIN_Pin, GPIO_PIN_SET);
        }
        else
        {
            HAL_GPIO_WritePin(TP_DIN_GPIO_Port,
                              TP_DIN_Pin, GPIO_PIN_RESET);
        }

        data <<= 1;

        /* 产生时钟脉冲 */
        HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                          TP_CLK_Pin, GPIO_PIN_RESET);

        Delay_us(1);

        HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                          TP_CLK_Pin, GPIO_PIN_SET);

        Delay_us(1);
    }
}

/*==========================================================
 * XPT2046 ADC 数据读取
 *==========================================================*/

/**
 * @brief 读取指定通道的 12 位 ADC 原始数据
 * @param cmd 通道命令
 * @return 12 位 ADC 原始值
 */
uint16_t XPT2046_ReadAD(uint8_t cmd)
{
    uint16_t data = 0;
    uint8_t i;

    /* 开始通信 */
    HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                      TP_CLK_Pin, GPIO_PIN_RESET);

    HAL_GPIO_WritePin(TP_DIN_GPIO_Port,
                      TP_DIN_Pin, GPIO_PIN_RESET);

    HAL_GPIO_WritePin(TP_CS_GPIO_Port,
                      TP_CS_Pin, GPIO_PIN_RESET);

    /* 发送通道命令 */
    XPT2046_WriteByte(cmd);

    /* 等待 ADC 转换 */
    Delay_us(6);

    /* 按照官方驱动时序，产生一次额外时钟脉冲 */
    HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                      TP_CLK_Pin, GPIO_PIN_RESET);

    Delay_us(1);

    HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                      TP_CLK_Pin, GPIO_PIN_SET);

    Delay_us(1);

    HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                      TP_CLK_Pin, GPIO_PIN_RESET);

    /* 读取 16 位数据 */
    for (i = 0; i < 16; i++)
    {
        HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                          TP_CLK_Pin, GPIO_PIN_RESET);

        Delay_us(1);

        HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                          TP_CLK_Pin, GPIO_PIN_SET);

        data <<= 1;

        if (HAL_GPIO_ReadPin(TP_DO_GPIO_Port,
                             TP_DO_Pin) == GPIO_PIN_SET)
        {
            data++;
        }

        Delay_us(1);
    }

    /* 提取有效的 12 位 ADC 数据 */
    data >>= 4;

    /* 结束通信 */
    HAL_GPIO_WritePin(TP_CS_GPIO_Port,
                      TP_CS_Pin, GPIO_PIN_SET);

    HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                      TP_CLK_Pin, GPIO_PIN_RESET);

    return data;
}

/*==========================================================
 * XPT2046 基础接口
 *==========================================================*/

/**
 * @brief 初始化触摸屏通信引脚状态
 * @note GPIO 已由 CubeMX 配置，这里不重复初始化
 */
void XPT2046_Init(void)
{
    /* 设置通信空闲状态 */
    HAL_GPIO_WritePin(TP_CS_GPIO_Port,
                      TP_CS_Pin, GPIO_PIN_SET);

    HAL_GPIO_WritePin(TP_CLK_GPIO_Port,
                      TP_CLK_Pin, GPIO_PIN_RESET);

    HAL_GPIO_WritePin(TP_DIN_GPIO_Port,
                      TP_DIN_Pin, GPIO_PIN_RESET);
}

/**
 * @brief GPIO 外部中断回调
 * @note PB9 下降沿表示触摸按下
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == TP_IRQ_Pin)
    {
        touch_press_event = 1;
    }
}

/**
 * @brief 读取 X、Y 两个方向的 ADC 原始数据
 * @param x X 方向原始数据指针
 * @param y Y 方向原始数据指针
 */
void XPT2046_ReadXY(uint16_t *x, uint16_t *y)
{
    if ((x == NULL) || (y == NULL))
    {
        return;
    }

    *x = XPT2046_ReadAD(XPT2046_CMD_RDX);
    *y = XPT2046_ReadAD(XPT2046_CMD_RDY);
}

/**
 * @brief 将 XPT2046 原始 ADC 坐标转换为 LCD 横屏坐标
 * @param x LCD 屏幕 X 坐标（0~319）
 * @param y LCD 屏幕 Y 坐标（0~239）
 */
void XPT2046_GetPoint(uint16_t *x, uint16_t *y)
{
    uint16_t raw_x;
    uint16_t raw_y;

    float lcd_x;
    float lcd_y;
    float corrected_x;
    float corrected_y;

    if ((x == NULL) || (y == NULL))
        return;

    /* 读取五次采样滤波后的原始数据 */
    XPT2046_ReadXY_Filtered(&raw_x, &raw_y);

    /* 二维仿射校准 */
    /* 第一级：原始 ADC 坐标转换 */
    lcd_x = 0.0008301945f * raw_x
          - 0.0934736635f * raw_y
          + 363.749253f;

    lcd_y = 0.0702099979f * raw_x
          - 0.0011237178f * raw_y
          - 26.3064839f;


    /* 第二级：根据五点实测数据进行误差修正 */
    corrected_x = 0.96057713f * lcd_x
                - 0.01130440f * lcd_y
                + 5.32494609f;

    corrected_y = -0.01450827f * lcd_x
                + 0.93663354f * lcd_y
                + 11.05292895f;

    lcd_x = corrected_x;
    lcd_y = corrected_y;

    /* 限制坐标范围 */
    if (lcd_x < 0)
        lcd_x = 0;
    else if (lcd_x > 319)
        lcd_x = 319;

    if (lcd_y < 0)
        lcd_y = 0;
    else if (lcd_y > 239)
        lcd_y = 239;

    *x = (uint16_t)(lcd_x + 0.5f);
    *y = (uint16_t)(lcd_y + 0.5f);
}


/**
 * @brief 对5次ADC采样进行排序，丢弃最大值和最小值后取平均
 */
static uint16_t XPT2046_ReadAverage(uint8_t cmd)
{
    uint16_t data[5];
    uint16_t temp;
    uint8_t i, j;

    /* 连续采样5次 */
    for (i = 0; i < 5; i++)
    {
        data[i] = XPT2046_ReadAD(cmd);
        Delay_us(5);
    }

    /* 从小到大排序 */
    for (i = 0; i < 4; i++)
    {
        for (j = 0; j < 4 - i; j++)
        {
            if (data[j] > data[j + 1])
            {
                temp = data[j];
                data[j] = data[j + 1];
                data[j + 1] = temp;
            }
        }
    }

    /* 丢弃最大值和最小值，取中间3个平均 */
    return (data[1] + data[2] + data[3]) / 3;
}

/**
 * @brief 获取经过简单滤波的触摸原始坐标
 */
void XPT2046_ReadXY_Filtered(uint16_t *x, uint16_t *y)
{
    if ((x == NULL) || (y == NULL))
        return;

    *x = XPT2046_ReadAverage(XPT2046_CMD_RDX);
    *y = XPT2046_ReadAverage(XPT2046_CMD_RDY);
}

/**
 * @brief 扫描触摸状态并更新坐标缓存
 */
void XPT2046_Scan(void)
{
    static uint8_t stable_pressed = 0;
    static uint8_t release_count = 0;

    uint8_t press_event;

    /* 安全读取并清除中断事件标志 */
    __disable_irq();

    press_event = touch_press_event;
    touch_press_event = 0;

    __enable_irq();

    /* 捕获到新的按下事件 */
    if ((stable_pressed == 0) && (press_event != 0))
    {
        stable_pressed = 1;
        touch_state = TOUCH_PRESS;

        /* 更新坐标缓存 */
        XPT2046_GetPoint(&touch_x, &touch_y);

        return;
    }

    /* 当前处于按下状态 */
    if (stable_pressed)
    {
        /* PB9 高电平表示已经松开 */
        if (HAL_GPIO_ReadPin(TP_IRQ_GPIO_Port,
                     TP_IRQ_Pin) == GPIO_PIN_SET)
        {
             if (release_count < 3)
            {
                release_count++;
            }

            /* 连续3次检测到高电平，确认松开 */
            if (release_count >= 3)
            {
                stable_pressed = 0;
                touch_state = TOUCH_UP;
                release_count = 0;
            }
            else
            {
                touch_state = TOUCH_MOVE;
            }
        }
        else
        {
            /* 重新检测到低电平，清除松开计数 */
            release_count = 0;

            touch_state = TOUCH_MOVE;

            /* 持续触摸时更新坐标缓存 */
            XPT2046_GetPoint(&touch_x, &touch_y);
        }
    }
    else
    {
        touch_state = TOUCH_RELEASE;
    }
}

/**
 * @brief 获取当前触摸状态
 */
XPT2046_State XPT2046_GetState(void)
{
    return touch_state;
}

/**
 * @brief 获取缓存的触摸状态和坐标
 * @param data 触摸数据结构体指针
 */
void XPT2046_GetData(XPT2046_Data *data)
{
    if (data == NULL)
    {
        return;
    }

    data->state = touch_state;
    data->x = touch_x;
    data->y = touch_y;
}
