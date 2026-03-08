#ifndef __WIFI_H
#define __WIFI_H

#include "main.h"

// 声明初始化函数
void WIFI_Init(void);

// 声明开启 AP 配网模式的函数
void WIFI_Start_AP_Config(void);

// 发送 AT 指令的底层通用函数
uint8_t WIFI_Send_AT_Cmd(char *cmd, char *ack, uint32_t timeout);

uint8_t WIFI_Sync_Time_From_Net(void);

// 巴法云专属信息
#define BEMFA_UID   "2fb583802c5c4dcabd9db2f6e48ea6a2"
#define BEMFA_TOPIC "SmartLock006"

// 声明巴法云相关函数
uint8_t WIFI_Connect_Bemfa(void);
void WIFI_Check_Bemfa_Cmd(void);
#endif
