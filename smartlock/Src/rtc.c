/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    rtc.c
  * @brief   This file provides code for the configuration
  *          of the RTC instances.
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
#include "rtc.h"

/* USER CODE BEGIN 0 */
#include "stdio.h"

/* USER CODE END 0 */

RTC_HandleTypeDef hrtc;

/* RTC init function */
void MX_RTC_Init(void)
{

  /* USER CODE BEGIN RTC_Init 0 */

  /* USER CODE END RTC_Init 0 */

  RTC_TimeTypeDef sTime = {0};
  RTC_DateTypeDef sDate = {0};

  /* USER CODE BEGIN RTC_Init 1 */

  /* USER CODE END RTC_Init 1 */
  /** Initialize RTC Only
  */
  hrtc.Instance = RTC;
  hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  hrtc.Init.AsynchPrediv = 127;
  hrtc.Init.SynchPrediv = 255;
  hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
  hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
  hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
  if (HAL_RTC_Init(&hrtc) != HAL_OK)
  {
    Error_Handler();
  }

  /* USER CODE BEGIN Check_RTC_BKUP */
	// 检查备份寄存器，如果我们写过暗号(这里改成 0x5051)，说明电池有电，时间是对的。
  // 直接 return，跳过下面 CubeMX 自动生成的把时间设为 2000 年的错误代码！
  if (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1) == 0x5052)
  {
      return; 
  }
  /* USER CODE END Check_RTC_BKUP */

  /** Initialize RTC and set the Time and Date
  */
  sTime.Hours = 0;
  sTime.Minutes = 0;
  sTime.Seconds = 0;
  sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
  sTime.StoreOperation = RTC_STOREOPERATION_RESET;
  if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN) != HAL_OK)
  {
    Error_Handler();
  }
  sDate.WeekDay = RTC_WEEKDAY_MONDAY;
  sDate.Month = RTC_MONTH_JANUARY;
  sDate.Date = 1;
  sDate.Year = 0;

  if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RTC_Init 2 */

  /* USER CODE END RTC_Init 2 */

}

void HAL_RTC_MspInit(RTC_HandleTypeDef* rtcHandle)
{

  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
  if(rtcHandle->Instance==RTC)
  {
  /* USER CODE BEGIN RTC_MspInit 0 */

  /* USER CODE END RTC_MspInit 0 */
  /** Initializes the peripherals clock
  */
    PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_RTC;
    PeriphClkInitStruct.RTCClockSelection = RCC_RTCCLKSOURCE_LSE;
    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
    {
      Error_Handler();
    }

    /* RTC clock enable */
    __HAL_RCC_RTC_ENABLE();
  /* USER CODE BEGIN RTC_MspInit 1 */

  /* USER CODE END RTC_MspInit 1 */
  }
}

void HAL_RTC_MspDeInit(RTC_HandleTypeDef* rtcHandle)
{

  if(rtcHandle->Instance==RTC)
  {
  /* USER CODE BEGIN RTC_MspDeInit 0 */

  /* USER CODE END RTC_MspDeInit 0 */
    /* Peripheral clock disable */
    __HAL_RCC_RTC_DISABLE();
  /* USER CODE BEGIN RTC_MspDeInit 1 */

  /* USER CODE END RTC_MspDeInit 1 */
  }
}

/* USER CODE BEGIN 1 */

void Init_RTC_Time(void)
{
    // 读取备份寄存器 DR1 的值
    // 如果不是 0x5050 (我们自己定义的一个魔数)，说明是第一次上电或者纽扣电池没电了
    if (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1) != 0x5052)
    {
        printf("RTC Lost Power! Setting default time...\r\n");
        
        RTC_TimeTypeDef sTime = {0};
        RTC_DateTypeDef sDate = {0};

        // 设置时间：假设现在是 20:00:00 (你可以自己改成现在的时间)
        sTime.Hours = 13;
        sTime.Minutes = 0;
        sTime.Seconds = 0;
        HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN);

        // 设置日期：2026年 2月 18日，星期三
        sDate.WeekDay = RTC_WEEKDAY_WEDNESDAY;
        sDate.Month = RTC_MONTH_FEBRUARY;
        sDate.Date = 19;
        sDate.Year = 26; // 26 代表 2026 年
        HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN);

        // 时间设置完毕后，往备份寄存器写入 0x5050 作为标记！
        // 只要纽扣电池不断电，这个 0x5050 就永远在，下次重启就不会再重置时间了
        HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, 0x5052);
    }
    else
    {
        printf("RTC Time is preserved by battery. Skip setting.\r\n");
    }
}

/* ==========================================================
 * 自定义函数：将 RTC 的年月日时分秒转换为绝对秒数 (Unix Timestamp)
 * ========================================================== */
uint32_t Get_Unix_Time(void) 
{
    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};

    // 获取当前 RTC 时间
    HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);

    // 标准公历转天数算法
    uint16_t y = sDate.Year + 2000;
    uint8_t m = sDate.Month;
    uint8_t d = sDate.Date;
    if (m <= 2) {
        m += 12;
        y -= 1;
    }
    
    // 计算自 1970-01-01 以来的总天数
    uint32_t days = (y * 365) + (y / 4) - (y / 100) + (y / 400) + (306 * (m + 1) / 10) + d - 719561;

    // 转换为绝对秒数 (结合时分秒)
    uint32_t unix_time = days * 86400 + sTime.Hours * 3600 + sTime.Minutes * 60 + sTime.Seconds;
    
    return unix_time;
}
/* USER CODE END 1 */
