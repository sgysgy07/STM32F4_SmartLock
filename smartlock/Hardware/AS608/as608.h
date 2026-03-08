#ifndef __AS608_H
#define __AS608_H

#include "main.h"

// 1. 定义长度宏
#define AS608_RX_MAX_LEN 128

// 2. 声明全局变量，供 stm32f4xx_it.c 等文件引用
extern uint8_t AS608_RX_Buf[AS608_RX_MAX_LEN];
extern volatile uint16_t AS608_RX_Len;

/* --- 指纹模块模式枚举 --- */
typedef enum {
    FP_MODE_IDLE = 0,
    FP_MODE_COMPARE,    // 比对模式
    FP_MODE_ENROLL      // 录入模式
} FP_Mode_t;

/* --- 指纹比对/录入步骤枚举 --- */
typedef enum {
    /* 比对步骤 */
    STEP_COMP_GET_IMG = 10,
    STEP_COMP_GEN_CHAR,
    STEP_COMP_SEARCH,
    
    /* 录入步骤 (预留) */
    STEP_ENR_GET_IMG1 = 20,
    STEP_ENR_GEN_CHAR1,
    STEP_ENR_GET_IMG2,
    STEP_ENR_GEN_CHAR2,
    STEP_ENR_REG_MODEL,
    STEP_ENR_STORE
} FP_Step_t;

/* --- 基础底层 API 函数声明 --- */
void AS608_Init(void);             // 初始化外设与中断
void AS608_Send_GetImage(void);    // 发送 PS_GetImage 指令
void AS608_Send_GenChar(uint8_t BufferID); // 发送 PS_GenChar 指令
void AS608_Send_Search(uint8_t BufferID, uint16_t StartPage, uint16_t PageNum); // 发送 PS_Search 指令

/* --- 数据解析与业务逻辑 API --- */
void AS608_Parse_Receive(void);    // 仅用于原始串口数据打印调试
uint8_t AS608_Get_Result(uint16_t *pMatchID, uint16_t *pMatchScore); // 解析应答包核心结果

/* --- 采集指纹信息与保存 --- */
void AS608_Send_RegModel(void);
void AS608_Send_StoreChar(uint8_t BufferID, uint16_t PageID);
void AS608_Start_Enroll(uint16_t new_id);
/**
 * @brief  [核心接口] 自动执行指纹状态机逻辑
 * @return 1: 指纹比对成功触发开锁, 0: 流程中或匹配失败
 */
uint8_t AS608_Check_And_Run_Logic(void); 
void AS608_Send_DeleteChar(uint16_t PageID, uint16_t N);
void AS608_Cancel_Enroll(void);

uint16_t AS608_Get_Empty_ID(void);
uint16_t AS608_Get_Valid_Template_Num(void);
void AS608_WakeUp(void); // 发送硬件唤醒刺激信号
void AS608_Restore_DMA(void);
#endif /* __AS608_H */
