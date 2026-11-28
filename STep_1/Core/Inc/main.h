/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "cmsis_os2.h"
/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */
// I2C1 互斥锁句柄 防止AHT20与OLED同时访问I2C总线
extern osMutexId_t i2c1MutexHandle;
// 消息队列句柄 用于其他任务向BLE任务发送信息
extern osMessageQueueId_t BLEQueueHandle;
// 蜂鸣器定时器句柄
extern osTimerId_t BeepTimerHandle;

extern osMessageQueueId_t ControlQueueHandle;

extern osMutexId_t FarmStateMutexHandle;

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define DRV8833_N1_Pin GPIO_PIN_1
#define DRV8833_N1_GPIO_Port GPIOA
#define DRV8833_N2_Pin GPIO_PIN_2
#define DRV8833_N2_GPIO_Port GPIOA
#define LIGHT_EN_Pin GPIO_PIN_3
#define LIGHT_EN_GPIO_Port GPIOA
#define KEY1_Pin GPIO_PIN_4
#define KEY1_GPIO_Port GPIOA
#define KEY3_Pin GPIO_PIN_6
#define KEY3_GPIO_Port GPIOA
#define KEY2_Pin GPIO_PIN_0
#define KEY2_GPIO_Port GPIOB
#define DHT11_Pin GPIO_PIN_13
#define DHT11_GPIO_Port GPIOB
#define SDA_Pin GPIO_PIN_10
#define SDA_GPIO_Port GPIOA
#define SCL_Pin GPIO_PIN_11
#define SCL_GPIO_Port GPIOA
#define Pump_Pin GPIO_PIN_12
#define Pump_GPIO_Port GPIOA

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
