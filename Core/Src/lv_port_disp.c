//LVGL 显示驱动接口
#include "lv_port_disp.h"
#include "lcd.h"

/* 屏幕分辨率 */
#define LV_PORT_HOR_RES    320
#define LV_PORT_VER_RES    240

/* 每次刷新 10 行，降低 SRAM 占用 */
#define LV_PORT_BUF_LINES  10

/* LVGL 显示缓冲区 */
static lv_color_t disp_buf1[LV_PORT_HOR_RES * LV_PORT_BUF_LINES];

static lv_disp_draw_buf_t draw_buf;
static lv_disp_drv_t disp_drv;

/**
 * @brief LVGL 显示刷新回调
 */
static void LV_Port_Disp_Flush(lv_disp_drv_t *disp,
                               const lv_area_t *area,
                               lv_color_t *color_p)
{
    uint16_t x1 = (uint16_t)area->x1;
    uint16_t y1 = (uint16_t)area->y1;
    uint16_t x2 = (uint16_t)area->x2;
    uint16_t y2 = (uint16_t)area->y2;

    /* 将 LVGL 像素数据交给 LCD 驱动 */
    LCD_WriteRGB565Buffer(x1, y1, x2, y2,
                          (const uint16_t *)color_p);

    /* 通知 LVGL：本次刷新完成 */
    lv_disp_flush_ready(disp);
}

/**
 * @brief 初始化 LVGL 显示驱动
 */
void LV_Port_Disp_Init(void)
{
    /* 初始化显示缓冲区 */
    lv_disp_draw_buf_init(&draw_buf,
                          disp_buf1,
                          NULL,
                          LV_PORT_HOR_RES * LV_PORT_BUF_LINES);

    /* 初始化显示驱动结构体 */
    lv_disp_drv_init(&disp_drv);

    disp_drv.hor_res = LV_PORT_HOR_RES;
    disp_drv.ver_res = LV_PORT_VER_RES;

    disp_drv.draw_buf = &draw_buf;
    disp_drv.flush_cb = LV_Port_Disp_Flush;

    /* 注册显示驱动 */
    lv_disp_drv_register(&disp_drv);
}
