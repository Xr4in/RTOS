
#include "lv_app.h"

/*==========================================================
 * 界面颜色
 *==========================================================*/
#define COLOR_BG       0x101820
#define COLOR_PANEL    0x1D2A35
#define COLOR_WHITE    0xFFFFFF
#define COLOR_GRAY     0x9EADB9
#define COLOR_TEMP     0xFFB347
#define COLOR_HUMI     0x42C8E8
#define COLOR_GREEN    0x45D483

/*==========================================================
 * 创建普通标签
 *==========================================================*/
static lv_obj_t *LV_App_Create_Label(lv_obj_t *parent,
                                     const char *text,
                                     uint32_t color,
                                     const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(label, font, 0);

    return label;
}

/*==========================================================
 * 创建数据卡片
 *==========================================================*/
static lv_obj_t *LV_App_Create_Card(lv_obj_t *parent,
                                    lv_coord_t x,
                                    const char *title,
                                    uint32_t value_color,
                                    const char *value)
{
    lv_obj_t *card;
    lv_obj_t *title_label;
    lv_obj_t *value_label;

    card = lv_obj_create(parent);

    lv_obj_set_size(card, 144, 125);
    lv_obj_set_pos(card, x, 51);

    lv_obj_set_style_bg_color(card,
                              lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 0, 0);

    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    title_label = LV_App_Create_Label(card,
                                      title,
                                      COLOR_GRAY,
                                      &lv_font_montserrat_14);

    lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 17);

    value_label = LV_App_Create_Label(card,
                                      value,
                                      value_color,
                                      &lv_font_montserrat_20);

    lv_obj_align(value_label, LV_ALIGN_CENTER, 0, 12);

    return card;
}

/*==========================================================
 * 初始化温湿度网关主界面
 *==========================================================*/
void LV_App_Init(void)
{
    lv_obj_t *screen;
    lv_obj_t *header;
    lv_obj_t *title;
    lv_obj_t *wifi;
    lv_obj_t *footer;
    lv_obj_t *footer_label;

    screen = lv_scr_act();

    /* 屏幕背景 */
    lv_obj_set_style_bg_color(screen,
                              lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    /*---------------- 顶部状态栏 ----------------*/
    header = lv_obj_create(screen);

    lv_obj_set_size(header, 320, 38);
    lv_obj_set_pos(header, 0, 0);

    lv_obj_set_style_bg_color(header,
                              lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);

    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    title = LV_App_Create_Label(header,
                                "ENVIRONMENT MONITOR",
                                COLOR_WHITE,
                                &lv_font_montserrat_14);

    lv_obj_align(title, LV_ALIGN_LEFT_MID, 12, 0);

    wifi = LV_App_Create_Label(header,
                               "Wi-Fi: OFF",
                               COLOR_GRAY,
                               &lv_font_montserrat_14);

    lv_obj_align(wifi, LV_ALIGN_RIGHT_MID, -12, 0);

    /*---------------- 温湿度数据显示区 ----------------*/
    LV_App_Create_Card(screen,
                       10,
                       "TEMPERATURE",
                       COLOR_TEMP,
                       "--.- C");

    LV_App_Create_Card(screen,
                       166,
                       "HUMIDITY",
                       COLOR_HUMI,
                       "-- %");

    /*---------------- 底部通信状态栏 ----------------*/
    footer = lv_obj_create(screen);

    lv_obj_set_size(footer, 300, 36);
    lv_obj_set_pos(footer, 10, 194);

    lv_obj_set_style_bg_color(footer,
                              lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(footer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(footer, 0, 0);
    lv_obj_set_style_radius(footer, 8, 0);
    lv_obj_set_style_pad_all(footer, 0, 0);

    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    footer_label = LV_App_Create_Label(
                       footer,
                       "RS485: WAIT   MQTT: OFFLINE",
                       COLOR_GREEN,
                       &lv_font_montserrat_14);

    lv_obj_center(footer_label);
}
