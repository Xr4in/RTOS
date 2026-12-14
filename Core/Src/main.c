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
#include "dma.h"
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
#include "esp8266.h"
#include "w25qxx.h"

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

/* W25Q64 JEDEC ID 测试变量 */
volatile uint8_t g_w25q64_jedec_id[3] = {0};
volatile HAL_StatusTypeDef g_w25q64_read_status = HAL_ERROR;

/* W25Q64 状态寄存器测试变量 */
volatile uint8_t g_w25q64_status_reg1 = 0xFF;
volatile HAL_StatusTypeDef g_w25q64_status_read_result = HAL_ERROR;

/* W25Q64 指定地址读取测试 */
volatile uint8_t g_w25q64_read_buffer[16] = {0};
volatile HAL_StatusTypeDef g_w25q64_data_read_result = HAL_ERROR;

/* W25Q64 扇区擦除测试 */
volatile HAL_StatusTypeDef g_w25q64_erase_result = HAL_ERROR;
volatile HAL_StatusTypeDef g_w25q64_erase_read_result = HAL_ERROR;
volatile uint8_t g_w25q64_erase_verify_buffer[16] = {0};

/* W25Q64 写入测试数据 */
uint8_t g_w25q64_test_write_buffer[16] =
{
    0x11, 0x22, 0x33, 0x44,
    0x55, 0x66, 0x77, 0x88,
    0xA5, 0x5A, 0x12, 0x34,
    0x56, 0x78, 0x9A, 0xBC
};
/* W25Q64 写入结果 */
volatile HAL_StatusTypeDef g_w25q64_write_result = HAL_ERROR;
/* W25Q64 写入后回读结果 */
volatile HAL_StatusTypeDef g_w25q64_verify_read_result = HAL_ERROR;
/* W25Q64 回读数据 */
volatile uint8_t g_w25q64_verify_buffer[16] = {0};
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
  MX_DMA_Init();
  MX_SPI3_Init();
  MX_USART2_UART_Init();
  MX_USART1_UART_Init();
  MX_SPI2_Init();
  /* USER CODE BEGIN 2 */

  /* W25Q64 JEDEC ID 读取测试 */
  g_w25q64_read_status =
      W25Q64_ReadJEDEC_ID((uint8_t *)g_w25q64_jedec_id);
  
  /* W25Q64 状态寄存器1读取测试 */
  g_w25q64_status_read_result =
      W25Q64_ReadStatusReg1(
          (uint8_t *)&g_w25q64_status_reg1
      );
  
  /* W25Q64 地址0读取16字节测试 */
  g_w25q64_data_read_result =
      W25Q64_ReadData(
          0x000000,
          (uint8_t *)g_w25q64_read_buffer,
          16
      );
  
  /* W25Q64 最后一个4KB扇区擦除测试 */
  g_w25q64_erase_result =
      W25Q64_EraseSector4K(0x7FF000UL);

  /* 只有擦除成功才读取验证 */
  if (g_w25q64_erase_result == HAL_OK)
  {
      g_w25q64_erase_read_result =
          W25Q64_ReadData(
              0x7FF000UL,
              (uint8_t *)g_w25q64_erase_verify_buffer,
              16
          );
  }
  /* W25Q64 写入及回读测试 */
  if (g_w25q64_erase_result == HAL_OK &&
      g_w25q64_erase_read_result == HAL_OK)
  {
      /* 写入16字节测试数据 */
      g_w25q64_write_result =
          W25Q64_PageProgram(
              0x7FF000UL,
              g_w25q64_test_write_buffer,
              16
          );

      /* 写入成功后读取回来 */
      if (g_w25q64_write_result == HAL_OK)
      {
          g_w25q64_verify_read_result =
              W25Q64_ReadData(
                  0x7FF000UL,
                  (uint8_t *)g_w25q64_verify_buffer,
                  16
              );
      }
  }

  /* 启动 ESP8266 USART1 DMA 接收 */
  if (ESP8266_Init() != HAL_OK)
  {
      Error_Handler();
  }
  RS485_Init();/* 初始化 RS485 通信 */
  LCD_Init();/* 初始化 LCD */
  XPT2046_Init();/* 初始化 XPT2046 */
  
  lv_init();/* 初始化 LVGL */
  LV_Port_Disp_Init();/* 初始化 LVGL 显示驱动 */
  LV_Port_Indev_Init();/* 初始化 LVGL 触摸输入 */
  LV_App_Init();/* 初始化温湿度网关主界面 */
  
  /* 动态数据更新测试 */
  LV_App_SetWifiStatus(1);     // Wi-Fi 已连接
  LV_App_SetMqttStatus(1);     // MQTT 已连接
  LV_App_SetRS485Status(LV_APP_RS485_WAIT);

  /* USER CODE END 2 */

  /* Init scheduler */
  osKernelInitialize();  /* Call init function for freertos objects (in cmsis_os2.c) */
  MX_FREERTOS_Init();

  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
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
