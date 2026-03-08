#ifndef __STEPPER_H
#define __STEPPER_H

#include "main.h"

// 暴露给外部的接口
void Stepper_Stop(void);
void Stepper_Rotate(uint16_t degrees, uint8_t dir);
void Stepper_OpenDoorAction(void);

#endif
