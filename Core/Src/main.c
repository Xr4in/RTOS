/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
#include "main.h"
#include "cmsis_os.h"
#include "spi.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "lcd.h"
#include "delay.h"
#include "xpt2046.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "lv_app.h"
#include "rs485.h"
#include "modbus.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define APP_RS485_TEST_ENABLED       0U
#define APP_RS485_TEST_PERIOD_MS     1000U
#define APP_RS485_TEST_TIMEOUT_MS    50U

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* XPT2046 原始 ADC 数据 */
uint16_t touch_x = 0;
uint16_t touch_y = 0;

/*
 * RS485 发送诊断量。保留为 volatile 全局变量，
 * 便于在 Keil Watch 中观察主循环是否调用发送及 HAL 返回结果。
 */
volatile uint32_t g_rs485_send_count = 0;
volatile uint32_t g_rs485_ok_count = 0;
volatile uint32_t g_rs485_error_count = 0;
volatile uint32_t g_rs485_timeout_count = 0;
volatile HAL_StatusTypeDef g_rs485_last_status = HAL_ERROR;
volatile uint32_t g_rs485_last_uart_error = 0;

/* Modbus 测试变量 */
volatile uint8_t g_modbus_test_enable = 1;

volatile uint32_t g_modbus_read_count = 0;
volatile uint32_t g_modbus_ok_count = 0;
volatile uint32_t g_modbus_error_count = 0;

volatile Modbus_Status g_modbus_last_status = MODBUS_ERROR_PARAM;

/* 传感器原始数据 */
volatile int16_t g_modbus_temperature = 0;
volatile uint16_t g_modbus_humidity = 0;

/* 最近一次读取时间 */
static uint32_t modbus_test_tick = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void MX_FREERTOS_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
  Delay_Init();  /* 初始化公共延时模块 */
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI3_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  RS485_Init();

  /* 初始化 LCD */
  LCD_Init();

  /* 初始化 XPT2046 */
  XPT2046_Init();

  /* 初始化 LVGL */
  lv_init();

  /* 初始化 LVGL 显示驱动 */
  LV_Port_Disp_Init();

  /* 初始化 LVGL 触摸输入 */
  LV_Port_Indev_Init();

  /* 初始化温湿度网关主界面 */
  LV_App_Init();
  
  /* 动态数据更新测试 */
  LV_App_SetWifiStatus(1);     // Wi-Fi 已连接
  LV_App_SetMqttStatus(1);     // MQTT 已连接
  LV_App_SetRS485Status(LV_APP_RS485_WAIT);

  /* USER CODE END 2 */

  /*
   * 当前处于外设逐项验证阶段，不启动 FreeRTOS 调度器。
   * 一旦 osKernelStart() 成功，程序不会返回这里；
   * 本阶段的 LVGL、触摸、数据刷新和 RS485 测试均依赖下面的裸机主循环。
   */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

/* 每隔 2 秒读取一次温湿度传感器 */
if (g_modbus_test_enable &&
    (HAL_GetTick() - modbus_test_tick >= 2000U))
{
    int16_t temperature = 0;
    uint16_t humidity = 0;

    modbus_test_tick = HAL_GetTick();

    g_modbus_read_count++;

    g_modbus_last_status =
        Modbus_ReadTemperatureHumidity(
            0x01,
            &temperature,
            &humidity
        );

    if (g_modbus_last_status == MODBUS_OK)
{
    g_modbus_ok_count++;

    /* 保存真实传感器数据 */
    g_modbus_temperature = temperature;
    g_modbus_humidity = humidity;

    /* 更新 LVGL 界面 */
    LV_App_SetTemperature(temperature);
    LV_App_SetHumidity(humidity);

    /* RS485 通信状态 */
    LV_App_SetRS485Status(LV_APP_RS485_OK);
}
else
{
    g_modbus_error_count++;

    /* 标记 RS485 通信异常 */
    LV_App_SetRS485Status(LV_APP_RS485_ERR);
}
}

    /* 扫描触摸输入 */
    XPT2046_Scan();

    /* 处理 LVGL 定时器和输入设备 */
    lv_timer_handler();

    // /* 每隔 1 秒刷新一次模拟数据 */
    // if (HAL_GetTick() - data_update_tick >= 1000)
    // {
    //     data_update_tick = HAL_GetTick();

    //     test_temperature += 1;
    //     test_humidity += 2;

    //     if (test_temperature > 300)
    //         test_temperature = 256;

    //     if (test_humidity > 800)
    //         test_humidity = 623;

    //     LV_App_SetTemperature(test_temperature);
    //     LV_App_SetHumidity(test_humidity);
    // }

    HAL_Delay(5);
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM7 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM7)
  {
    HAL_IncTick();
    /*
     * 本工程由 CubeMX 将 HAL 时基配置为 TIM7，SysTick 不承担 1 ms 时基。
     * LVGL 的定时器和输入轮询依赖该 tick 递增，因此必须与 HAL tick 同步推进。
     */
    lv_tick_inc(1);
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
