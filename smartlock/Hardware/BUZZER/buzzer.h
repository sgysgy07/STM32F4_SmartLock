#ifndef __BUZZER_H
#define __BUZZER_H

#include "main.h"

// 宏定义，方便调用
#define BUZZER_ON()    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_SET)
#define BUZZER_OFF()   HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET)

void Buzzer_Init(void);
void Buzzer_Beep_IT(uint16_t delay_ms); // 修改为非阻塞版本 (IT代表中断/定时器驱动的非阻塞感觉)

#endif
