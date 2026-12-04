// 温湿度网关主界面实现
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
#define COLOR_RED      0xFF5555

/*==========================================================
 * 界面控件指针
 *==========================================================*/
static lv_obj_t *temp_value_label = NULL;
static lv_obj_t *humi_value_label = NULL;

static lv_obj_t *wifi_status_label = NULL;
static lv_obj_t *mqtt_status_label = NULL;
static lv_obj_t *rs485_status_label = NULL;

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
 * 返回数据数值标签，方便后续动态更新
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

    return value_label;
}

/*==========================================================
 * 初始化温湿度网关主界面
 *==========================================================*/
void LV_App_Init(void)
{
    lv_obj_t *screen;
    lv_obj_t *header;
    lv_obj_t *title;
    lv_obj_t *footer;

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

    wifi_status_label = LV_App_Create_Label(
                            header,
                            "Wi-Fi: OFF",
                            COLOR_GRAY,
                            &lv_font_montserrat_14);

    lv_obj_align(wifi_status_label,
                 LV_ALIGN_RIGHT_MID, -12, 0);

    /*---------------- 温湿度数据显示区 ----------------*/
    temp_value_label = LV_App_Create_Card(
                           screen,
                           10,
                           "TEMPERATURE",
                           COLOR_TEMP,
                           "--.- C");

    humi_value_label = LV_App_Create_Card(
                           screen,
                           166,
                           "HUMIDITY",
                           COLOR_HUMI,
                           "--.- %");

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

    rs485_status_label = LV_App_Create_Label(
                             footer,
                             "RS485: WAIT",
                             COLOR_GRAY,
                             &lv_font_montserrat_14);

    lv_obj_align(rs485_status_label,
                 LV_ALIGN_LEFT_MID, 10, 0);

    mqtt_status_label = LV_App_Create_Label(
                            footer,
                            "MQTT: OFF",
                            COLOR_GRAY,
                            &lv_font_montserrat_14);

    lv_obj_align(mqtt_status_label,
                 LV_ALIGN_RIGHT_MID, -10, 0);
}

/*==========================================================
 * 更新温度
 * 输入单位：0.1℃
 *==========================================================*/
void LV_App_SetTemperature(int16_t temperature_x10)
{
    int32_t value;

    if (temp_value_label == NULL)
        return;

    value = temperature_x10;

    if (value < 0)
    {
        value = -value;

        lv_label_set_text_fmt(temp_value_label,
                              "-%ld.%ld C",
                              (long)(value / 10),
                              (long)(value % 10));
    }
    else
    {
        lv_label_set_text_fmt(temp_value_label,
                              "%ld.%ld C",
                              (long)(value / 10),
                              (long)(value % 10));
    }
}

/*==========================================================
 * 更新湿度
 * 输入单位：0.1%
 *==========================================================*/
void LV_App_SetHumidity(uint16_t humidity_x10)
{
    if (humi_value_label == NULL)
        return;

    lv_label_set_text_fmt(humi_value_label,
                          "%u.%u %%",
                          (unsigned int)(humidity_x10 / 10),
                          (unsigned int)(humidity_x10 % 10));
}

/*==========================================================
 * 更新 Wi-Fi 状态
 *==========================================================*/
void LV_App_SetWifiStatus(uint8_t connected)
{
    if (wifi_status_label == NULL)
        return;

    if (connected)
    {
        lv_label_set_text(wifi_status_label, "Wi-Fi: ON");
        lv_obj_set_style_text_color(
            wifi_status_label, lv_color_hex(COLOR_GREEN), 0);
    }
    else
    {
        lv_label_set_text(wifi_status_label, "Wi-Fi: OFF");
        lv_obj_set_style_text_color(
            wifi_status_label, lv_color_hex(COLOR_GRAY), 0);
    }
}

/*==========================================================
 * 更新 MQTT 状态
 *==========================================================*/
void LV_App_SetMqttStatus(uint8_t connected)
{
    if (mqtt_status_label == NULL)
        return;

    if (connected)
    {
        lv_label_set_text(mqtt_status_label, "MQTT: ON");
        lv_obj_set_style_text_color(
            mqtt_status_label, lv_color_hex(COLOR_GREEN), 0);
    }
    else
    {
        lv_label_set_text(mqtt_status_label, "MQTT: OFF");
        lv_obj_set_style_text_color(
            mqtt_status_label, lv_color_hex(COLOR_GRAY), 0);
    }
}

/*==========================================================
 * 更新 RS485 发送状态
 *==========================================================*/
void LV_App_SetRS485Status(LV_App_RS485State state)
{
    if (rs485_status_label == NULL)
        return;

    switch (state)
    {
        case LV_APP_RS485_OK:
            lv_label_set_text(rs485_status_label, "RS485: OK");
            lv_obj_set_style_text_color(
                rs485_status_label, lv_color_hex(COLOR_GREEN), 0);
            break;

        case LV_APP_RS485_ERR:
            lv_label_set_text(rs485_status_label, "RS485: ERR");
            lv_obj_set_style_text_color(
                rs485_status_label, lv_color_hex(COLOR_RED), 0);
            break;

        case LV_APP_RS485_WAIT:
        default:
            lv_label_set_text(rs485_status_label, "RS485: WAIT");
            lv_obj_set_style_text_color(
                rs485_status_label, lv_color_hex(COLOR_GRAY), 0);
            break;
    }
}
