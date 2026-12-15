/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "modbus.h"
#include "lv_app.h"
#include "xpt2046.h"
#include "lvgl.h"
#include "esp8266.h"
#include <string.h>
#include "mqtt.h"
#include <stdio.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* 传感器数据消息 */
typedef struct
{
    int16_t temperature_x10;
    uint16_t humidity_x10;
    Modbus_Status status;
    uint8_t valid;

} SensorMessage_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ESP8266 手机热点配置 */
#define ESP8266_WIFI_SSID       "Redmi"
#define ESP8266_WIFI_PASSWORD   "12345678"
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* MQTT PUBLISH 报文生成测试 */
uint8_t g_mqtt_test_packet[128];
uint16_t g_mqtt_test_packet_len = 0U;
volatile uint8_t g_mqtt_test_result = 0U;

uint8_t g_mqtt_publish_packet[256];
uint16_t g_mqtt_publish_packet_len = 0U;
volatile uint8_t g_mqtt_publish_test_result = 0U;

/* MQTT PUBLISH 实际发送结果
 * 0：等待发送
 * 1：ESP8266 返回 SEND OK
 * 2：发送失败
 */
volatile uint8_t g_mqtt_publish_send_result = 0U;
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
/* 温湿度数据消息队列 */
static osMessageQueueId_t sensorQueueHandle = NULL;

/* main.c 中定义的 Modbus 诊断变量 */
extern volatile uint8_t g_modbus_test_enable;
extern volatile uint32_t g_modbus_read_count;
extern volatile uint32_t g_modbus_ok_count;
extern volatile uint32_t g_modbus_error_count;
extern volatile Modbus_Status g_modbus_last_status;
extern volatile int16_t g_modbus_temperature;
extern volatile uint16_t g_modbus_humidity;

/* ESP8266 Wi-Fi 和 IP 查询测试变量 */
volatile uint8_t g_at_test_state = 0;

/* 最终 AT+CIFSR 查询结果 */
volatile uint8_t g_at_test_result = 0;

/* Wi-Fi 连接命令结果 */
volatile uint8_t g_wifi_join_result = 0;

/* IP 查询响应 */
volatile uint16_t g_at_response_len = 0;
char g_at_response_capture[256] = {0};

/* 保存 Wi-Fi 连接命令原始响应 */
volatile uint16_t g_wifi_join_response_len = 0;
char g_wifi_join_response_capture[256] = {0};

/* TCP 单连接模式设置结果 */
volatile uint8_t g_tcp_mux_result = 0;
/* TCP 连接命令结果 */
volatile uint8_t g_tcp_connect_result = 0;

/* MQTT CONNECT 实际发送与应答测试 */
volatile uint8_t g_mqtt_connect_state = 0U;


/*
 * 0：等待
 * 1：CONNACK 成功
 * 2：Broker 拒绝连接
 * 3：等待超时
 * 4：发送失败
 * 5：TCP 提前断开
 */
volatile uint8_t g_mqtt_connack_result = 0U;

volatile char g_mqtt_send_response_capture[128] = {0};
volatile uint8_t g_mqtt_tcp_closed_stage = 0U;
volatile uint8_t g_mqtt_tcp_closed_before_payload = 0U;

/* MQTT 失败位置诊断 */
volatile uint8_t g_mqtt_fail_stage = 0U;
volatile uint8_t g_mqtt_fail_at_result = 0U;

volatile uint8_t g_mqtt_connack_bytes[4] = {0};
volatile uint16_t g_mqtt_connack_len = 0U;

/* USER CODE END Variables */
/* Definitions for lvgl_task */
osThreadId_t lvgl_taskHandle;
const osThreadAttr_t lvgl_task_attributes = {
  .name = "lvgl_task",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};

/* Definitions for sensor_task */
osThreadId_t sensor_taskHandle;
const osThreadAttr_t sensor_task_attributes = {
  .name = "sensor_task",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void LVGLTask(void *argument);
void SensorTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* 创建温湿度消息队列：最多保存4条消息 */
  sensorQueueHandle = osMessageQueueNew(
      4,
      sizeof(SensorMessage_t),
      NULL
    );

  if (sensorQueueHandle == NULL)
  {
      Error_Handler();
  }

  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of lvgl_task */
  lvgl_taskHandle = osThreadNew(LVGLTask, NULL, &lvgl_task_attributes);

  /* creation of sensor_task */
  sensor_taskHandle = osThreadNew(SensorTask, NULL, &sensor_task_attributes);


  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  if (lvgl_taskHandle == NULL ||
        sensor_taskHandle == NULL)
    {
        Error_Handler();
    }
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_LVGLTask */
/**
  * @brief  Function implementing the lvgl_task thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_LVGLTask */
void LVGLTask(void *argument)
{
  /* USER CODE BEGIN LVGLTask */
        SensorMessage_t message;

        
        /* ESP8266 AT 单次响应捕获状态 */
            uint32_t at_test_tick = 0;
            ESP8266_AT_Result at_result;
            const char *at_response;

        char mqtt_cipsend_command[32];
        uint8_t mqtt_connack_buffer[4];
        uint16_t mqtt_connack_read_len;
        uint32_t mqtt_connack_tick = 0U;

        /* MQTT 定时上传控制 */
        uint32_t mqtt_publish_tick = 0U;
        uint8_t mqtt_publish_wait_started = 0U;

        /* MQTT/TCP 重连等待控制 */
        uint32_t mqtt_reconnect_tick = 0U;
        uint8_t mqtt_reconnect_wait_started = 0U;

        /* MQTT 实时温湿度数据 */
        char mqtt_publish_payload[96];
        int32_t mqtt_temperature_x10;
        uint32_t mqtt_temperature_abs_x10;
        uint16_t mqtt_humidity_x10;
        const char *mqtt_temperature_sign;

        /* ESP8266 调试标签 */
        lv_obj_t *esp_debug_label;
        uint32_t esp_debug_last_tick = 0;

        (void)argument;
        
        at_test_tick = HAL_GetTick();

        /* 创建 ESP8266 调试标签 */
        esp_debug_label = lv_label_create(lv_scr_act());

        lv_label_set_text(
            esp_debug_label,
            "ESP RX:0 OV:0 ER:0 EC:00 RC:0"
        );


        /* 设置位置，避免贴近屏幕底部 */
        lv_obj_set_pos(esp_debug_label, 5, 145);

        /* 设置字体 */
        lv_obj_set_style_text_font(
            esp_debug_label,
            &lv_font_montserrat_14,
            LV_PART_MAIN
        );

        /* 设置醒目的绿色文字 */
        lv_obj_set_style_text_color(
            esp_debug_label,
            lv_color_hex(0x00FF00),
            LV_PART_MAIN
        );

        /* 设置深色背景 */
        lv_obj_set_style_bg_color(
            esp_debug_label,
            lv_color_hex(0x202020),
            LV_PART_MAIN
        );

        lv_obj_set_style_bg_opa(
            esp_debug_label,
            LV_OPA_COVER,
            LV_PART_MAIN
        );

        /* 确保标签显示在最前面 */
        lv_obj_move_foreground(esp_debug_label);

        /* ================= MQTT CONNECT 报文生成测试 ================= */

        g_mqtt_test_packet_len = MQTT_BuildConnect(
            g_mqtt_test_packet,
            sizeof(g_mqtt_test_packet),
            "STM32F407_ENV_TEST",
            60U
        );

        if (g_mqtt_test_packet_len > 0U)
        {
            g_mqtt_test_result = 1U;
        }
        else
        {
            g_mqtt_test_result = 2U;
        }

        /* 等待传感器数据就绪后，再动态生成 MQTT PUBLISH */
        g_mqtt_publish_packet_len = 0U;
        g_mqtt_publish_test_result = 0U;

        for (;;)
        {
            /*
            * 取出所有待处理消息。
            * 如果有多条消息，依次处理，保证界面状态最终更新到最新。
            */
            while (osMessageQueueGet(
                        sensorQueueHandle,
                        &message,
                        NULL,
                        0U) == osOK)
            {
                if (message.valid != 0U)
                {
                    LV_App_SetTemperature(message.temperature_x10);
                    LV_App_SetHumidity(message.humidity_x10);

                    LV_App_SetRS485Status(LV_APP_RS485_OK);
                }
                else
                {
                    /*
                    * 读取失败只更新通信状态，
                    * 不覆盖上一次有效温湿度。
                    */
                    LV_App_SetRS485Status(LV_APP_RS485_ERR);
                }
            }

            /* 处理 ESP8266 UART 接收恢复 */
            ESP8266_ProcessRecovery();

        /* ================= ESP8266 Wi-Fi / IP 测试 ================= */

        /* 持续处理 ESP8266 接收数据 */
        ESP8266_AT_Process();

        /* 状态0：等待3秒，启动手机热点连接 */
        if (g_at_test_state == 0U)
        {
            if ((HAL_GetTick() - at_test_tick) >= 3000U)
            {
                if (ESP8266_AT_Start(
                        "AT+CWJAP=\"" ESP8266_WIFI_SSID "\",\"" ESP8266_WIFI_PASSWORD "\"",
                        30000U) == ESP8266_AT_RESULT_WAITING)
                {
                    g_at_test_state = 1U;
                }
                else
                {
                    g_wifi_join_result =
                        ESP8266_AT_RESULT_SEND_ERROR;

                    g_at_test_result =
                        ESP8266_AT_RESULT_SEND_ERROR;

                    g_at_test_state = 5U;
                }
            }
        }

        /* 状态1：等待手机热点连接命令结果 */
        else if (g_at_test_state == 1U)
        {
            at_result = ESP8266_AT_GetResult();

            if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                at_response = ESP8266_AT_GetResponse();

                strncpy(
                    g_wifi_join_response_capture,
                    at_response,
                    sizeof(g_wifi_join_response_capture) - 1U
                );

                g_wifi_join_response_capture[
                    sizeof(g_wifi_join_response_capture) - 1U
                ] = '\0';

                g_wifi_join_response_len =
                    (uint16_t)strlen(g_wifi_join_response_capture);

                g_wifi_join_result = (uint8_t)at_result;

                if (at_result == ESP8266_AT_RESULT_OK)
                {
                    /* 开始等待 WIFI GOT IP */
                    at_test_tick = HAL_GetTick();
                    g_at_test_state = 2U;
                }
                else
                {
                    g_at_test_result = (uint8_t)at_result;
                    g_at_test_state = 5U;
                }
            }
        }

        /* 状态2：等待 ESP8266 获取 IP */
        else if (g_at_test_state == 2U)
        {
            if (g_esp8266_wifi_got_ip != 0U)
            {
                g_at_test_state = 3U;
            }
            else if ((HAL_GetTick() - at_test_tick) >= 10000U)
            {
                /* 命令已成功，但没有观察到获取IP事件 */
                g_at_test_result = ESP8266_AT_RESULT_TIMEOUT;
                g_at_test_state = 5U;
            }
        }

        /* 状态3：发送 IP 查询命令 */
        else if (g_at_test_state == 3U)
        {
            if (ESP8266_AT_Start("AT+CIFSR", 5000U) ==
                ESP8266_AT_RESULT_WAITING)
            {
                g_at_test_state = 4U;
            }
            else
            {
                g_at_test_result = ESP8266_AT_RESULT_SEND_ERROR;
                g_at_test_state = 5U;
            }
        }

        /* 状态4：等待 IP 查询结果 */
        else if (g_at_test_state == 4U)
        {
            at_result = ESP8266_AT_GetResult();

            if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                at_response = ESP8266_AT_GetResponse();

                strncpy(
                    g_at_response_capture,
                    at_response,
                    sizeof(g_at_response_capture) - 1U
                );

                g_at_response_capture[
                    sizeof(g_at_response_capture) - 1U
                ] = '\0';

                g_at_response_len =
                    (uint16_t)strlen(g_at_response_capture);

                g_at_test_result = (uint8_t)at_result;

                g_at_test_state = 5U;
            }
        }

        /* 状态5：设置 ESP8266 为单连接模式 */
        else if (g_at_test_state == 5U)
        {
            /* 每次开始 TCP 测试前清除旧 TCP 状态 */
            g_esp8266_tcp_connected = 0U;
            g_esp8266_tcp_closed = 0U;

            if (ESP8266_AT_Start("AT+CIPMUX=0", 5000U) ==
                ESP8266_AT_RESULT_WAITING)
            {
                g_at_test_state = 6U;
            }
            else
            {
                g_tcp_mux_result = ESP8266_AT_RESULT_SEND_ERROR;
                g_at_test_result = ESP8266_AT_RESULT_SEND_ERROR;
                g_at_test_state = 9U;
            }
        }

        /* 状态6：等待单连接模式设置结果 */
        else if (g_at_test_state == 6U)
        {
            at_result = ESP8266_AT_GetResult();

            if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                g_tcp_mux_result = (uint8_t)at_result;

                if (at_result == ESP8266_AT_RESULT_OK)
                {
                    g_at_test_state = 7U;
                }
                else
                {
                    g_at_test_result = (uint8_t)at_result;
                    g_at_test_state = 9U;
                }
            }
        }

        /* 状态7：启动 TCP 连接 */
        else if (g_at_test_state == 7U)
        {
            /* 清除上一次 TCP 连接的状态 */
            g_esp8266_tcp_connected = 0U;
            g_esp8266_tcp_closed = 0U;

            if (ESP8266_AT_Start(
                    "AT+CIPSTART=\"TCP\",\"broker.emqx.io\",1883",
                    20000U) == ESP8266_AT_RESULT_WAITING)
            {
                at_test_tick = HAL_GetTick();
                g_at_test_state = 8U;
            }
            else
            {
                g_tcp_connect_result = ESP8266_AT_RESULT_SEND_ERROR;
                g_at_test_result = ESP8266_AT_RESULT_SEND_ERROR;
                g_at_test_state = 13U;
            }
        }

        /* 状态8：等待 TCP 命令结果和连接事件 */
        else if (g_at_test_state == 8U)
        {
            at_result = ESP8266_AT_GetResult();

            /* ESP8266 明确返回失败 */
            if ((at_result == ESP8266_AT_RESULT_ERROR) ||
                (at_result == ESP8266_AT_RESULT_SEND_ERROR) ||
                (at_result == ESP8266_AT_RESULT_OVERFLOW) ||
                (at_result == ESP8266_AT_RESULT_TIMEOUT))
            {
                g_tcp_connect_result = (uint8_t)at_result;
                g_at_test_result = (uint8_t)at_result;
                g_at_test_state = 9U;
            }
            /* 命令收到OK，并且确认TCP CONNECT事件 */
            else if ((at_result == ESP8266_AT_RESULT_OK) &&
                    (g_esp8266_tcp_connected != 0U))
            {
                g_tcp_connect_result = ESP8266_AT_RESULT_OK;
                g_at_test_result = ESP8266_AT_RESULT_OK;
                g_at_test_state = 9U;
            }
            /* 等待连接事件或命令响应超时 */
            else if ((HAL_GetTick() - at_test_tick) >= 20000U)
            {
                g_tcp_connect_result = ESP8266_AT_RESULT_TIMEOUT;
                g_at_test_result = ESP8266_AT_RESULT_TIMEOUT;
                g_at_test_state = 9U;
            }
        }

        /* ================= MQTT CONNECT 测试 ================= */

        /* 状态9：启动 CIPSEND，申请发送 MQTT CONNECT */
        else if (g_at_test_state == 9U)
        {
            if ((g_esp8266_tcp_closed != 0U) &&
                (g_mqtt_tcp_closed_stage == 0U))
            {
                g_mqtt_tcp_closed_stage = 9U;
            }
            if (g_esp8266_tcp_connected == 0U)
            {
                g_mqtt_connack_result = 5U;
                g_mqtt_connect_state = 1U;
                g_at_test_state = 13U;
            }
            else
            {
                snprintf(
                    mqtt_cipsend_command,
                    sizeof(mqtt_cipsend_command),
                    "AT+CIPSEND=%u",
                    (unsigned int)g_mqtt_test_packet_len
                );

                if (ESP8266_AT_Start(
                        mqtt_cipsend_command,
                        5000U) == ESP8266_AT_RESULT_WAITING)
                {
                    g_at_test_state = 10U;
                    g_mqtt_connect_state = 2U;
                }
                else
                {
                    g_mqtt_fail_stage = 9U;
                    g_mqtt_fail_at_result = (uint8_t)ESP8266_AT_GetResult();

                    g_mqtt_connack_result = 4U;
                    g_mqtt_connect_state = 1U;
                    g_at_test_state = 13U;
                }
            }
        }

        /* 状态10：等待 ESP8266 返回 > */
        else if (g_at_test_state == 10U)
        {
            at_result = ESP8266_AT_GetResult();

            if ((g_esp8266_tcp_closed != 0U) &&
                (g_mqtt_tcp_closed_stage == 0U))
            {
                g_mqtt_tcp_closed_stage = 10U;
            }
            if (at_result == ESP8266_AT_RESULT_PROMPT)
            {
                /*
                 * 记录消费发送提示符时是否已经看到 CLOSED。
                 * 该值只表示解析层已知状态；若 CLOSED 随后才被解析，
                 * 需要结合事件轨迹判断其与 Recv/SEND FAIL 的先后。
                 */
                g_mqtt_tcp_closed_before_payload =
                    g_esp8266_tcp_closed;

                if (ESP8266_SendData(
                        g_mqtt_test_packet,
                        g_mqtt_test_packet_len) == HAL_OK)
                {
                    g_at_test_state = 11U;
                    g_mqtt_connect_state = 3U;
                }
                else
                {
                    g_mqtt_connack_result = 4U;
                    g_mqtt_connect_state = 1U;
                    g_at_test_state = 13U;
                }
            }
            else if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                g_mqtt_fail_stage = 10U;
                g_mqtt_fail_at_result = (uint8_t)at_result;

                g_mqtt_connack_result = 4U;
                g_mqtt_connect_state = 1U;
                g_at_test_state = 13U;
            }
        }

        /* 状态11：等待 ESP8266 返回 SEND OK */
        else if (g_at_test_state == 11U)
        {
            at_result = ESP8266_AT_GetResult();

            if ((g_esp8266_tcp_closed != 0U) &&
                (g_mqtt_tcp_closed_stage == 0U))
            {
                g_mqtt_tcp_closed_stage = 11U;
            }
            if (at_result == ESP8266_AT_RESULT_SEND_OK)
            {
                mqtt_connack_tick = HAL_GetTick();

                g_mqtt_connack_len = 0U;
                g_mqtt_connack_result = 0U;

                g_mqtt_connect_state = 4U;
                g_at_test_state = 12U;
            }
            else if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                at_response = ESP8266_AT_GetResponse();

                strncpy(
                    (char *)g_mqtt_send_response_capture,
                    at_response,
                    sizeof(g_mqtt_send_response_capture) - 1U
                );

                g_mqtt_send_response_capture[
                    sizeof(g_mqtt_send_response_capture) - 1U
                ] = '\0';

                g_mqtt_fail_stage = 11U;
                g_mqtt_fail_at_result = (uint8_t)at_result;

                g_mqtt_connack_result = 4U;
                g_mqtt_connect_state = 1U;
                g_at_test_state = 13U;
            }
        }

        /* 状态12：等待 MQTT CONNACK */
        else if (g_at_test_state == 12U)
        {
            if ((g_esp8266_tcp_closed != 0U) &&
                (g_mqtt_tcp_closed_stage == 0U))
            {
                g_mqtt_tcp_closed_stage = 12U;
            }
            /* 检查 TCP 是否收到数据 */
            if (ESP8266_TcpAvailable() >= 4U)
            {
                mqtt_connack_read_len = ESP8266_TcpRead(
                    mqtt_connack_buffer,
                    sizeof(mqtt_connack_buffer)
                );

                g_mqtt_connack_len = mqtt_connack_read_len;

                if (mqtt_connack_read_len == 4U)
                {
                    uint8_t i;

                    for (i = 0U; i < 4U; i++)
                    {
                        g_mqtt_connack_bytes[i] =
                            mqtt_connack_buffer[i];
                    }

                    /*
                    * MQTT 3.1.1 CONNACK：
                    * 20 02 00 00 = 连接成功
                    */
                    if ((mqtt_connack_buffer[0] == 0x20U) &&
                        (mqtt_connack_buffer[1] == 0x02U) &&
                        (mqtt_connack_buffer[2] == 0x00U) &&
                        (mqtt_connack_buffer[3] == 0x00U))
                    {
                        g_mqtt_connack_result = 1U;
                    }
                    else if ((mqtt_connack_buffer[0] == 0x20U) &&
                            (mqtt_connack_buffer[1] == 0x02U))
                    {
                        g_mqtt_connack_result = 2U;
                    }
                    else
                    {
                        g_mqtt_fail_stage = 12U;
                        g_mqtt_fail_at_result = (uint8_t)ESP8266_AT_GetResult();

                        g_mqtt_connack_result = 4U;
                    }

                    /* CONNACK 成功，且 TCP 仍然连接，开始 PUBLISH */
                    if ((g_mqtt_connack_result == 1U) &&
                        (g_esp8266_tcp_connected != 0U))
                    {
                        g_mqtt_publish_send_result = 0U;
                        g_mqtt_connect_state = 5U;
                        g_at_test_state = 14U;
                    }
                    else
                    {
                        g_mqtt_connect_state = 1U;
                        g_at_test_state = 13U;
                    }
                }
            }

            /* Broker 提前断开 */
            else if (g_esp8266_tcp_closed != 0U)
            {
                g_mqtt_connack_result = 5U;
                g_mqtt_connect_state = 1U;
                g_at_test_state = 13U;
            }

            /* 等待 CONNACK 最多5秒 */
            else if ((HAL_GetTick() - mqtt_connack_tick) >= 5000U)
            {
                g_mqtt_connack_result = 3U;
                g_mqtt_connect_state = 1U;
                g_at_test_state = 13U;
            }
        }

        /* 状态13：等待后重新建立 TCP 和 MQTT */
        else if (g_at_test_state == 13U)
        {
            /* 第一次进入时记录时间 */
            if (mqtt_reconnect_wait_started == 0U)
            {
                mqtt_reconnect_tick = HAL_GetTick();
                mqtt_reconnect_wait_started = 1U;
            }

            /* 每隔5秒检查一次是否可以重连 */
            else if ((HAL_GetTick() - mqtt_reconnect_tick) >= 5000U)
            {
                if (g_esp8266_wifi_got_ip != 0U)
                {
                    mqtt_reconnect_wait_started = 0U;

                    /* Wi-Fi 已恢复，但 TCP 已断开 */
                    if ((g_esp8266_tcp_connected == 0U) ||
                        (g_esp8266_tcp_closed != 0U))
                    {
                        g_at_test_state = 7U;
                    }
                    else
                    {
                        /* TCP 仍然连接，重新进行 MQTT CONNECT */
                        g_mqtt_connack_result = 0U;
                        g_mqtt_connect_state = 0U;
                        g_at_test_state = 9U;
                    }
                }
            }
        }

        /* ================= MQTT PUBLISH 发送 ================= */

        /* 状态14：读取真实传感器数据，构造并申请发送 MQTT PUBLISH */
        else if (g_at_test_state == 14U)
        {
            /* 检查 TCP 连接和传感器是否至少成功采集过一次 */
            if ((g_esp8266_tcp_connected == 0U) ||
                (g_modbus_ok_count == 0U))
            {
                g_mqtt_publish_send_result = 2U;
                g_mqtt_fail_stage = 14U;

                g_at_test_state = 17U;
            }
            else
            {
                /* 读取最近一次有效的温湿度数据 */
                mqtt_temperature_x10 =
                    (int32_t)g_modbus_temperature;

                mqtt_humidity_x10 = g_modbus_humidity;

                /* 处理温度正负号 */
                if (mqtt_temperature_x10 < 0)
                {
                    mqtt_temperature_sign = "-";

                    mqtt_temperature_abs_x10 =
                        (uint32_t)(-mqtt_temperature_x10);
                }
                else
                {
                    mqtt_temperature_sign = "";

                    mqtt_temperature_abs_x10 =
                        (uint32_t)mqtt_temperature_x10;
                }

                /* 生成 JSON 字符串，保留一位小数 */
                snprintf(
                    mqtt_publish_payload,
                    sizeof(mqtt_publish_payload),
                    "{\"temperature\":%s%lu.%lu,\"humidity\":%u.%u}",
                    mqtt_temperature_sign,
                    (unsigned long)(mqtt_temperature_abs_x10 / 10U),
                    (unsigned long)(mqtt_temperature_abs_x10 % 10U),
                    (unsigned int)(mqtt_humidity_x10 / 10U),
                    (unsigned int)(mqtt_humidity_x10 % 10U)
                );

                /* 使用真实传感器数据重新构造 MQTT PUBLISH */
                g_mqtt_publish_packet_len = MQTT_BuildPublish(
                    g_mqtt_publish_packet,
                    sizeof(g_mqtt_publish_packet),
                    "stm32/env/data",
                    mqtt_publish_payload
                );

                if (g_mqtt_publish_packet_len == 0U)
                {
                    g_mqtt_publish_test_result = 2U;
                    g_mqtt_publish_send_result = 2U;
                    g_mqtt_fail_stage = 14U;

                    g_at_test_state = 17U;
                }
                else
                {
                    g_mqtt_publish_test_result = 1U;

                    /* 申请发送 MQTT PUBLISH */
                    snprintf(
                        mqtt_cipsend_command,
                        sizeof(mqtt_cipsend_command),
                        "AT+CIPSEND=%u",
                        (unsigned int)g_mqtt_publish_packet_len
                    );

                    if (ESP8266_AT_Start(
                            mqtt_cipsend_command,
                            5000U) == ESP8266_AT_RESULT_WAITING)
                    {
                        g_at_test_state = 15U;
                    }
                    else
                    {
                        g_mqtt_publish_send_result = 2U;
                        g_mqtt_fail_stage = 14U;
                        g_mqtt_fail_at_result =
                            (uint8_t)ESP8266_AT_GetResult();

                        g_at_test_state = 17U;
                    }
                }
            }
        }

        /* 状态15：等待 ESP8266 返回 >，然后发送 PUBLISH */
        else if (g_at_test_state == 15U)
        {
            at_result = ESP8266_AT_GetResult();

            if (at_result == ESP8266_AT_RESULT_PROMPT)
            {
                if (ESP8266_SendData(
                        g_mqtt_publish_packet,
                        g_mqtt_publish_packet_len) == HAL_OK)
                {
                    g_at_test_state = 16U;
                }
                else
                {
                    g_mqtt_publish_send_result = 2U;
                    g_mqtt_fail_stage = 15U;
                    g_mqtt_fail_at_result =
                        (uint8_t)ESP8266_AT_GetResult();

                    g_at_test_state = 17U;
                }
            }
            else if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                g_mqtt_publish_send_result = 2U;
                g_mqtt_fail_stage = 15U;
                g_mqtt_fail_at_result = (uint8_t)at_result;

                g_at_test_state = 17U;
            }
            else if (g_esp8266_tcp_closed != 0U)
            {
                g_mqtt_publish_send_result = 2U;
                g_mqtt_fail_stage = 15U;

                g_at_test_state = 17U;
            }
        }

        /* 状态16：等待 ESP8266 返回 SEND OK */
        else if (g_at_test_state == 16U)
        {
            at_result = ESP8266_AT_GetResult();

            if (at_result == ESP8266_AT_RESULT_SEND_OK)
            {
                g_mqtt_publish_send_result = 1U;
                g_at_test_state = 17U;
            }
            else if (at_result != ESP8266_AT_RESULT_WAITING)
            {
                g_mqtt_publish_send_result = 2U;
                g_mqtt_fail_stage = 16U;
                g_mqtt_fail_at_result = (uint8_t)at_result;

                g_at_test_state = 17U;
            }
            else if (g_esp8266_tcp_closed != 0U)
            {
                g_mqtt_publish_send_result = 2U;
                g_mqtt_fail_stage = 16U;

                g_at_test_state = 17U;
            }
        }

        /* 状态17：等待5秒，准备下一次上传或重连 */
        else if (g_at_test_state == 17U)
        {
            /* 第一次进入时记录时间 */
            if (mqtt_publish_wait_started == 0U)
            {
                mqtt_publish_tick = HAL_GetTick();
                mqtt_publish_wait_started = 1U;
            }

            /* 等待5秒 */
            else if ((HAL_GetTick() - mqtt_publish_tick) >= 5000U)
            {
                mqtt_publish_wait_started = 0U;

                /* TCP 正常，继续定时上传 */
                if ((g_esp8266_tcp_connected != 0U) &&
                    (g_esp8266_tcp_closed == 0U))
                {
                    g_mqtt_publish_send_result = 0U;
                    g_mqtt_publish_test_result = 0U;

                    g_at_test_state = 14U;
                }
                /* TCP 断开，但 Wi-Fi 已恢复 */
                else if (g_esp8266_wifi_got_ip != 0U)
                {
                    /* 重新建立 TCP */
                    g_at_test_state = 7U;
                }
                /*
                * Wi-Fi 尚未恢复：
                * 留在状态17，等待下一次检查。
                */
            }
        }
                /* 扫描触摸 */
                XPT2046_Scan();

                /* 每隔500ms刷新ESP8266网络调试状态 */
                if ((HAL_GetTick() - esp_debug_last_tick) >= 500U)
                {
                    esp_debug_last_tick = HAL_GetTick();

                    lv_label_set_text_fmt(
                        esp_debug_label,

                        "ESP STATE:%u\n"
                        "WIFI:%u IP:%u TCP:%u CLOSED:%u\n"
                        "JOIN:%u IPQ:%u MUX:%u TCPQ:%u\n"
                        "UART RX:%lu ER:%lu\n"
                        "TCP RX:%u TOV:%lu\n"
                        "MSTATE:%u MRESULT:%u",

                        (unsigned int)g_at_test_state,

                        (unsigned int)g_esp8266_wifi_connected,
                        (unsigned int)g_esp8266_wifi_got_ip,
                        (unsigned int)g_esp8266_tcp_connected,
                        (unsigned int)g_esp8266_tcp_closed,

                        (unsigned int)g_wifi_join_result,
                        (unsigned int)g_at_test_result,
                        (unsigned int)g_tcp_mux_result,
                        (unsigned int)g_tcp_connect_result,

                        (unsigned long)g_esp8266_rx_count,
                        (unsigned long)g_esp8266_rx_error,

                        (unsigned int)ESP8266_TcpAvailable(),
                        (unsigned long)g_esp8266_tcp_rx_overflow,

                        (unsigned int)g_mqtt_connect_state,
                        (unsigned int)g_mqtt_connack_result
                    );
                }

        /* 处理 LVGL 定时器和界面刷新 */
        lv_timer_handler();

        /* 让出 CPU */
        osDelay(5);
  }
  /* USER CODE END LVGLTask */
}

/* USER CODE BEGIN Header_SensorTask */
/**
* @brief Function implementing the sensor_task thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_SensorTask */
void SensorTask(void *argument)
{
  /* USER CODE BEGIN SensorTask */
  /* Infinite loop */
  SensorMessage_t message;

  int16_t temperature = 0;
  uint16_t humidity = 0;

  (void)argument;

  for (;;)
  {
      if (g_modbus_test_enable != 0U)
      {
          g_modbus_read_count++;

          /* 读取 Modbus 温湿度寄存器 */
          message.status = Modbus_ReadTemperatureHumidity(
              0x01,
              &temperature,
              &humidity
          );

          g_modbus_last_status = message.status;

          if (message.status == MODBUS_OK)
          {
              message.temperature_x10 = temperature;
              message.humidity_x10 = humidity;
              message.valid = 1U;

              /* 保存最新的有效数据，方便 Keil Watch 观察 */
              g_modbus_temperature = temperature;
              g_modbus_humidity = humidity;

              g_modbus_ok_count++;
          }
          else
          {
              message.temperature_x10 = 0;
              message.humidity_x10 = 0;
              message.valid = 0U;

              g_modbus_error_count++;
          }

          /*
           * 发送消息。
           * 如果队列已满，先丢弃最旧的一条，再尝试发送最新消息。
           */
          if (osMessageQueuePut(
                  sensorQueueHandle,
                  &message,
                  0U,
                  0U) != osOK)
          {
              SensorMessage_t oldMessage;

              (void)osMessageQueueGet(
                  sensorQueueHandle,
                  &oldMessage,
                  NULL,
                  0U
              );

              (void)osMessageQueuePut(
                  sensorQueueHandle,
                  &message,
                  0U,
                  0U
              );
          }
      }

      /* 两次采集之间等待2秒 */
      osDelay(2000);
  }

  /* USER CODE END SensorTask */
}



/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

