//LVGL 触摸输入驱动接口
#include "lv_port_indev.h"
#include "xpt2046.h"

/* LVGL 触摸输入设备驱动 */
static lv_indev_drv_t indev_drv;

/*==========================================================
 * LVGL 触摸输入调试变量
 *==========================================================*/
volatile uint32_t lv_indev_read_count = 0;
volatile uint8_t lv_indev_last_state = 0;
volatile uint16_t lv_indev_last_x = 0;
volatile uint16_t lv_indev_last_y = 0;

/**
 * @brief LVGL 触摸读取回调
 *
 * XPT2046_Scan() 在主循环中执行，
 * 此处只读取已经缓存的触摸状态和坐标。
 */
static void LV_Port_Indev_Read(lv_indev_drv_t *indev,
                               lv_indev_data_t *data)
{
    XPT2046_Data touch;

    (void)indev;

    /* 记录 LVGL 输入回调执行次数 */
    lv_indev_read_count++;

    /* 获取 XPT2046 缓存数据 */
    XPT2046_GetData(&touch);

    /* 保存调试数据 */
    lv_indev_last_state = (uint8_t)touch.state;
    lv_indev_last_x = touch.x;
    lv_indev_last_y = touch.y;

    /* 更新触摸坐标 */
    data->point.x = touch.x;
    data->point.y = touch.y;

    /* 转换触摸状态 */
    if ((touch.state == TOUCH_PRESS) ||
        (touch.state == TOUCH_MOVE))
    {
        data->state = LV_INDEV_STATE_PR;
    }
    else
    {
        data->state = LV_INDEV_STATE_REL;
    }

    data->continue_reading = false;
}

/**
 * @brief 初始化 LVGL 触摸输入设备
 */
void LV_Port_Indev_Init(void)
{
    lv_indev_drv_init(&indev_drv);

    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = LV_Port_Indev_Read;

    lv_indev_drv_register(&indev_drv);
}
