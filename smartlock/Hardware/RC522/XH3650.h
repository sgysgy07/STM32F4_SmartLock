#ifndef __XH3650_H
#define __XH3650_H

#include "main.h"

// 暴露给外部的接收缓冲区和长度
extern uint8_t rfid_rx_buf[64];
extern uint8_t rfid_rx_len;
extern uint8_t rfid_rx_byte;

// 暴露工作模式变量给 UI 层
extern volatile uint8_t g_rfid_work_mode;

// 函数声明
void XH3650_Process(void);
void XH3650_UART_RxCallback(void);

#endif
