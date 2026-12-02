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
#include "gpio.h"
#include "lcd.h"
#include "delay.h"
#include "xpt2046.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* XPT2046 原始 ADC 数据 */
uint16_t touch_x = 0;
uint16_t touch_y = 0;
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
  /* USER CODE BEGIN 2 */
  LCD_Init();
  XPT2046_Init();  /* 初始化 XPT2046 触摸驱动 */
  /* USER CODE END 2 */

  /* Init scheduler */
	//freertos����
  //osKernelInitialize();  /* Call init function for freertos objects (in cmsis_os2.c) */
  //MX_FREERTOS_Init();
  //osKernelStart();

  /* We should never get here as control is now taken by the scheduler */
 /* 清屏 */
LCD_Clear(WHITE);
uint16_t old_x = 0;
uint16_t old_y = 0;
uint8_t has_old_point = 0;

/*==========================================================
 * 五点触摸校准准星
 * 屏幕逻辑分辨率：320 × 240
 *==========================================================*/

/* 左上角：20, 20 */
LCD_Fill(15, 19, 25, 20, BLACK);
LCD_Fill(19, 15, 20, 25, BLACK);

/* 右上角：299, 20 */
LCD_Fill(294, 19, 304, 20, BLACK);
LCD_Fill(298, 15, 299, 25, BLACK);

/* 左下角：20, 219 */
LCD_Fill(15, 218, 25, 219, BLACK);
LCD_Fill(19, 214, 20, 224, BLACK);

/* 右下角：299, 219 */
LCD_Fill(294, 218, 304, 219, BLACK);
LCD_Fill(298, 214, 299, 224, BLACK);

/* 中心：160, 120 */
LCD_Fill(145, 119, 155, 120, BLACK);
LCD_Fill(165, 119, 175, 120, BLACK);
LCD_Fill(159, 105, 160, 115, BLACK);
LCD_Fill(159, 125, 160, 135, BLACK);

/* 显示坐标标签 */
LCD_ShowString(50, 10, "X:", BLACK, WHITE);
LCD_ShowString(50, 30, "Y:", BLACK, WHITE);
/* 显示测试标题 */
// LCD_ShowString(10, 10, "Touch Test", BLACK, WHITE);

// /* 显示 X、Y 标签 */
// LCD_ShowString(10, 50, "X:", BLACK, WHITE);
// LCD_ShowString(10, 80, "Y:", BLACK, WHITE);

// /* 显示触摸状态 */
// LCD_ShowString(10, 110, "Touch: Testing", BLACK, WHITE);
  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
    uint16_t lcd_x = 0;
    uint16_t lcd_y = 0;

    uint16_t x1, y1, x2, y2;

    /* 检测是否按下触摸屏 */
    if (HAL_GPIO_ReadPin(TP_IRQ_GPIO_Port, TP_IRQ_Pin) == GPIO_PIN_RESET)
    {
        XPT2046_GetPoint(&lcd_x, &lcd_y);

        /* 显示当前触摸坐标 */
        LCD_ShowNum(35, 10, lcd_x, 3, BLACK, WHITE);
        LCD_ShowNum(35, 30, lcd_y, 3, BLACK, WHITE);

        /* 擦除上一次红点 */
        if (has_old_point)
        {
            x1 = (old_x > 2) ? old_x - 2 : 0;
            y1 = (old_y > 2) ? old_y - 2 : 0;
            x2 = (old_x < 317) ? old_x + 2 : 319;
            y2 = (old_y < 237) ? old_y + 2 : 239;

            LCD_Fill(x1, y1, x2, y2, WHITE);
        }

        /* 绘制当前红点 */
        x1 = (lcd_x > 2) ? lcd_x - 2 : 0;
        y1 = (lcd_y > 2) ? lcd_y - 2 : 0;
        x2 = (lcd_x < 317) ? lcd_x + 2 : 319;
        y2 = (lcd_y < 237) ? lcd_y + 2 : 239;

        LCD_Fill(x1, y1, x2, y2, RED);

        old_x = lcd_x;
        old_y = lcd_y;
        has_old_point = 1;
    }
    else
    {
        /* 松开触控笔后擦除红点 */
        if (has_old_point)
        {
            x1 = (old_x > 2) ? old_x - 2 : 0;
            y1 = (old_y > 2) ? old_y - 2 : 0;
            x2 = (old_x < 317) ? old_x + 2 : 319;
            y2 = (old_y < 237) ? old_y + 2 : 239;

            LCD_Fill(x1, y1, x2, y2, WHITE);

            has_old_point = 0;
        }
    }

    HAL_Delay(30);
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
