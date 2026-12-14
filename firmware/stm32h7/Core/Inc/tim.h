/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    tim.h
  * @brief   This file contains all the function prototypes for
  *          the tim.c file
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
#ifndef __TIM_H__
#define __TIM_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

extern TIM_HandleTypeDef htim3;

/*
 * Kênh PWM dự phòng trên PA15 / TIM2_CH1 — xem servo.c phần "PWM du phong".
 *
 * PA15 đã được chứng minh chạy servo thật trên chính board này (dự án
 * SmartHome cũ, commit trước 2026-12-07 dùng PA15/TIM2_CH1/GPIO_AF1_TIM2).
 * Nó xuất cùng một xung 50 Hz y hệt PC6, nên nếu PC6 chết (board này đã có
 * tiền lệ: PD9/LCD_RST hỏng), dây tín hiệu servo chỉ cần chuyển sang PA15 là
 * chạy, không phải sửa firmware.
 */
extern TIM_HandleTypeDef htim2;

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

void MX_TIM3_Init(void);
void MX_TIM2_Init(void);

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);

/* USER CODE BEGIN Prototypes */

/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif

#endif /* __TIM_H__ */

