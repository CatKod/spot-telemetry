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
#include "stm32h7xx_hal.h"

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
#define US_TRIG_Pin GPIO_PIN_0
#define US_TRIG_GPIO_Port GPIOA
#define US_ECHO_Pin GPIO_PIN_1
#define US_ECHO_GPIO_Port GPIOA
#define RFID_CS_Pin GPIO_PIN_4
#define RFID_CS_GPIO_Port GPIOA
#define RFID_RST_Pin GPIO_PIN_0
#define RFID_RST_GPIO_Port GPIOB
#define SD_CS_Pin GPIO_PIN_12
#define SD_CS_GPIO_Port GPIOE
#define CTP_RST_Pin GPIO_PIN_14
#define CTP_RST_GPIO_Port GPIOE
#define CTP_INT_Pin GPIO_PIN_15
#define CTP_INT_GPIO_Port GPIOE
#define LCD_CS_Pin GPIO_PIN_12
#define LCD_CS_GPIO_Port GPIOB
#define LCD_RS_Pin GPIO_PIN_8
#define LCD_RS_GPIO_Port GPIOD
#define LCD_RST_Pin GPIO_PIN_9
#define LCD_RST_GPIO_Port GPIOD
#define LED_Pin GPIO_PIN_10
#define LED_GPIO_Port GPIOD
#define SERVO_PWM_Pin GPIO_PIN_6
#define SERVO_PWM_GPIO_Port GPIOC
#define IR_SLOT_5_Pin GPIO_PIN_5
#define IR_SLOT_5_GPIO_Port GPIOD
#define IR_SLOT_10_Pin GPIO_PIN_6
#define IR_SLOT_10_GPIO_Port GPIOD
#define IR_SLOT_4_Pin GPIO_PIN_7
#define IR_SLOT_4_GPIO_Port GPIOD
#define IR_SLOT_9_Pin GPIO_PIN_9
#define IR_SLOT_9_GPIO_Port GPIOG
#define IR_SLOT_3_Pin GPIO_PIN_10
#define IR_SLOT_3_GPIO_Port GPIOG
#define IR_SLOT_8_Pin GPIO_PIN_11
#define IR_SLOT_8_GPIO_Port GPIOG
#define IR_SLOT_2_Pin GPIO_PIN_12
#define IR_SLOT_2_GPIO_Port GPIOG
#define IR_SLOT_7_Pin GPIO_PIN_13
#define IR_SLOT_7_GPIO_Port GPIOG
#define IR_SLOT_1_Pin GPIO_PIN_14
#define IR_SLOT_1_GPIO_Port GPIOG
#define IR_SLOT_6_Pin GPIO_PIN_15
#define IR_SLOT_6_GPIO_Port GPIOG

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
