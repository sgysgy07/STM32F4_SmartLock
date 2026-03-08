#ifndef UI_LOCK_H
#define UI_LOCK_H

#include "lvgl.h"
#include <stdbool.h>

/*定义外部变量，让其他文件也能读取开门状态 === */
volatile extern uint8_t g_need_open_door ; // 0:静止, 1:需要开门

// 初始化函数
void ui_lock_init(void);
// 添加WiFi状态更新接口
void ui_update_wifi_status(bool connected);
// 全局复位函数 (给 freertos.c 唤醒屏幕时调用)
void ui_reset_global(void);
void ui_show_unlock_success(void);
void ui_enter_sleep_mode(void); // 休眠函数

void ui_show_unlock_overlay(void);
void ui_hide_unlock_overlay(void);

// 暴露给外部的接口：获取锁定状态和处理解锁结果
bool ui_is_system_locked(void);
bool ui_is_unlock_allowed(void);
void ui_handle_unlock_result(bool is_success, uint16_t fp_id);
bool ui_is_in_normal_mode(void);

// 供 as608.c 调用的录入状态提示更新函数
void ui_show_enroll_msg(uint8_t step);
//开机图片
void ui_create_boot_screen(void);
void ui_remove_boot_screen(void);


extern volatile uint8_t g_safe_mode; // 暴露安全模式状态

bool ui_is_fp_allowed(void);         // 统一判断当前状态是否允许指纹识别
uint32_t Get_Current_Days(void);     // RTC 天数换算工具

void ui_create_card_setup_screen(void);
void ui_rfid_feedback(uint8_t mode, int8_t result);

extern lv_obj_t * scr_main; // 暴露主屏幕句柄
void ui_handle_card_unlock_result(bool is_success, uint8_t slot);

#endif

