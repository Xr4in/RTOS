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

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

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

/* ESP8266 单次 AT 原始响应测试变量 */
volatile HAL_StatusTypeDef g_at_tx_status = HAL_BUSY;
volatile uint16_t g_at_rx_len = 0;
volatile uint8_t g_at_ok = 0;

/* 保存 ESP8266 返回的原始字节 */
uint8_t g_at_rx_capture[64] = {0};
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
  if (lvgl_taskHandle == NULL || sensor_taskHandle == NULL)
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
    uint8_t at_test_state = 0;
    uint8_t esp_rx_sink[32];
    uint16_t i;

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
  lv_obj_set_pos(esp_debug_label, 5, 195);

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


      /* ESP8266 单次 AT 原始响应捕获测试 */
if (at_test_state == 0U)
{
    /* 等待 STM32 启动后 3 秒 */
    if ((HAL_GetTick() - at_test_tick) >= 3000U)
    {
        /* 清空发送 AT 之前的历史接收数据 */
        while (ESP8266_Read(esp_rx_sink,
                            sizeof(esp_rx_sink)) > 0U)
        {
            /* 只清除旧数据，不保存 */
        }

        /* 清空本次捕获区 */
        for (i = 0U; i < sizeof(g_at_rx_capture); i++)
        {
            g_at_rx_capture[i] = 0U;
        }

        g_at_rx_len = 0U;
        g_at_ok = 0U;

        /* 发送一次 AT 命令 */
        g_at_tx_status = ESP8266_SendCommand("AT");

        /* 记录发送完成后的时间 */
        at_test_tick = HAL_GetTick();

        if (g_at_tx_status == HAL_OK)
        {
            /* 进入等待响应阶段 */
            at_test_state = 1U;
        }
        else
        {
            /* 发送失败，不再自动重复发送 */
            at_test_state = 2U;
        }
    }
}
else if (at_test_state == 1U)
{
    /* 发送 AT 后等待 1000ms，期间绝不读取接收缓冲区 */
    if ((HAL_GetTick() - at_test_tick) >= 1000U)
    {
        /* 一次性读取最多 64 字节 */
        g_at_rx_len = ESP8266_Read(
            g_at_rx_capture,
            sizeof(g_at_rx_capture)
        );

        /* 在实际接收长度内查找连续的 OK */
        g_at_ok = 0U;

        for (i = 0U; (i + 1U) < g_at_rx_len; i++)
        {
            if ((g_at_rx_capture[i] == 'O') &&
                (g_at_rx_capture[i + 1U] == 'K'))
            {
                g_at_ok = 1U;
                break;
            }
        }

        /* 测试结束，不自动重复发送 */
        at_test_state = 2U;
    }
}

      /* 扫描触摸 */
      XPT2046_Scan();

            /* 每隔500ms刷新ESP8266接收状态 */
      if ((HAL_GetTick() - esp_debug_last_tick) >= 500U)
      {
          esp_debug_last_tick = HAL_GetTick();

          lv_label_set_text_fmt(
                esp_debug_label,
                "ESP RX:%lu OV:%lu ER:%lu EC:%02lX RC:%lu",
                (unsigned long)g_esp8266_rx_count,
                (unsigned long)g_esp8266_rx_overflow,
                (unsigned long)g_esp8266_rx_error,
                (unsigned long)g_esp8266_uart_error_code,
                (unsigned long)g_esp8266_rx_recover_count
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

