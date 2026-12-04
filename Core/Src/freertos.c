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
  /* Infinite loop */
  SensorMessage_t message;

  (void)argument;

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

      /* 扫描触摸 */
      XPT2046_Scan();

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

