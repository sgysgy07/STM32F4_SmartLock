#include "buzzer.h"
#include "FreeRTOS.h"
#include "timers.h"

// 定义一个软件定时器句柄
TimerHandle_t BuzzerTimerHandle = NULL;

// 软件定时器的回调函数：时间一到，自动关闭蜂鸣器
void BuzzerTimerCallback(TimerHandle_t xTimer) {
    BUZZER_OFF();
}

void Buzzer_Init(void) {
    BUZZER_OFF(); // 初始化时确保关闭
    
    // 创建单次软件定时器 (One-Shot Timer)
    // 参数: 名字, 周期(默认给个初始值比如30ms), pdFALSE(单次执行), ID(0), 回调函数
    if(BuzzerTimerHandle == NULL) {
        BuzzerTimerHandle = xTimerCreate("BuzzerTimer", 
                                         pdMS_TO_TICKS(30), 
                                         pdFALSE, 
                                         (void *)0, 
                                         BuzzerTimerCallback);
    }
}

// 非阻塞鸣叫函数
void Buzzer_Beep_IT(uint16_t delay_ms) {
    if (BuzzerTimerHandle != NULL) {
        BUZZER_ON(); // 立即打开蜂鸣器
        
        // 修改定时器周期为你传入的 delay_ms，并启动定时器
        // 如果连续快速按键，xTimerChangePeriod 会重置定时器，防止出现杂音
        xTimerChangePeriod(BuzzerTimerHandle, pdMS_TO_TICKS(delay_ms), 0);
        xTimerStart(BuzzerTimerHandle, 0);
    }
}
