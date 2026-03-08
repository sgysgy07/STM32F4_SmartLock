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
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */


/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define ESP8266_CH_PD_Pin GPIO_PIN_2
#define ESP8266_CH_PD_GPIO_Port GPIOE
#define FINGER_TOUCH_Pin GPIO_PIN_1
#define FINGER_TOUCH_GPIO_Port GPIOF
#define FINGER_TOUCH_EXTI_IRQn EXTI1_IRQn
#define LED_RED_Pin GPIO_PIN_6
#define LED_RED_GPIO_Port GPIOF
#define LED_GREEN_Pin GPIO_PIN_7
#define LED_GREEN_GPIO_Port GPIOF
#define LCD_BL_Pin GPIO_PIN_9
#define LCD_BL_GPIO_Port GPIOF
#define AS608_TX_Pin GPIO_PIN_2
#define AS608_TX_GPIO_Port GPIOA
#define AS608_RX_Pin GPIO_PIN_3
#define AS608_RX_GPIO_Port GPIOA
#define MOTOR_IN4_Pin GPIO_PIN_0
#define MOTOR_IN4_GPIO_Port GPIOG
#define ESP8266_TX_Pin GPIO_PIN_10
#define ESP8266_TX_GPIO_Port GPIOB
#define ESP8266_RX_Pin GPIO_PIN_11
#define ESP8266_RX_GPIO_Port GPIOB
#define WM8978_LRC_Pin GPIO_PIN_12
#define WM8978_LRC_GPIO_Port GPIOB
#define WM8978_BCLK_Pin GPIO_PIN_13
#define WM8978_BCLK_GPIO_Port GPIOB
#define WM8978_DACDAT_Pin GPIO_PIN_15
#define WM8978_DACDAT_GPIO_Port GPIOB
#define MOTOR_IN1_Pin GPIO_PIN_11
#define MOTOR_IN1_GPIO_Port GPIOD
#define MOTOR_IN3_Pin GPIO_PIN_2
#define MOTOR_IN3_GPIO_Port GPIOG
#define MOTOR_IN2_Pin GPIO_PIN_4
#define MOTOR_IN2_GPIO_Port GPIOG
#define BUZZER_Pin GPIO_PIN_7
#define BUZZER_GPIO_Port GPIOG
#define TS_INT_Pin GPIO_PIN_8
#define TS_INT_GPIO_Port GPIOG
#define WM8978_MCLK_Pin GPIO_PIN_6
#define WM8978_MCLK_GPIO_Port GPIOC
#define RC522_TX_Pin GPIO_PIN_9
#define RC522_TX_GPIO_Port GPIOA
#define RC522_RX_Pin GPIO_PIN_10
#define RC522_RX_GPIO_Port GPIOA
#define TS_SDA_Pin GPIO_PIN_3
#define TS_SDA_GPIO_Port GPIOD
#define TS_RST_Pin GPIO_PIN_6
#define TS_RST_GPIO_Port GPIOD
#define TS_SCL_Pin GPIO_PIN_7
#define TS_SCL_GPIO_Port GPIOD
#define SD_CD_Pin GPIO_PIN_14
#define SD_CD_GPIO_Port GPIOG
#define ESP8266_RST_Pin GPIO_PIN_15
#define ESP8266_RST_GPIO_Port GPIOG
#define EEPROM_SCL_Pin GPIO_PIN_8
#define EEPROM_SCL_GPIO_Port GPIOB
#define EEPROM_SDA_Pin GPIO_PIN_9
#define EEPROM_SDA_GPIO_Port GPIOB
/* USER CODE BEGIN Private defines */

	
/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
