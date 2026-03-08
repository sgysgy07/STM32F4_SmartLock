/**
 * @file ui_lock.c
 * @brief 智能门锁 UI 逻辑核心文件
 */

#include "ui_lock.h"
#include "main.h"  // 必须包含，用于控制 LED/GPIO
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "rtc.h"
#include "eeprom.h"
#include "as608.h"
#include "buzzer.h"
#include "logger.h"
#include "wifi.h"

LV_FONT_DECLARE(my_font_chinese_28);
LV_FONT_DECLARE(lv_font_montserrat_48); 

/* ============================================================ */
/* 专门用来单独放大 0~9 数字字体的绘制拦截回调 */
/* ============================================================ */
static void kb_draw_part_cb(lv_event_t * e) {
    lv_obj_draw_part_dsc_t * dsc = lv_event_get_draw_part_dsc(e);
    
    // 确保当前正在绘制的是按钮矩阵的按钮 (Items)
    if(dsc->class_p == &lv_btnmatrix_class && dsc->part == LV_PART_ITEMS) {
        
        // 在 btnm_map 里：ID 0~8 对应数字 "1"~"9", ID 10 对应数字 "0"
        if(dsc->id <= 8 || dsc->id == 10) {
            // 只有数字才使用自带的 48 号大字体
            dsc->label_dsc->font = &lv_font_montserrat_48;
        }
    }
}
/* ============================================================ */
/* 用户配置参数                         */
/* ============================================================ */

/* 在内存中保存当前密码的全局变量 */
char g_current_password[PWD_MAX_LEN] = {0};
char g_admin_password[PWD_MAX_LEN] = {0};
/*定义全局变量，让其他文件也能读取开门状态 === */
volatile uint8_t g_need_open_door = 0; // 0:静止, 1:需要开门 
/* 语音播报请求标志位 */
volatile uint8_t g_voice_prompt = 0;   // 0:无, 1:成功(ok), 2:错误(no), 3:锁定(wait)，4:关锁(lock)

volatile uint8_t g_start_wifi_ap = 0;  // 0:空闲, 1:请求开启热点配网
extern volatile uint8_t g_wifi_connected;
extern volatile uint8_t g_start_wifi_ap;

static lv_obj_t * lbl_wifi_icon = NULL;
#define LOCKOUT_TIME_MS 60000

/* 开锁成功后自动复位时间 (单位: 毫秒) */
#define AUTO_RESET_TIME_MS 5000

/* 最大容许错误次数 */
#define MAX_ERROR_COUNT 5

static lv_obj_t * boot_overlay = NULL;
extern volatile uint8_t g_system_ready; // 引入系统就绪标志位
extern volatile bool is_screen_on;

extern uint32_t Get_Unix_Time(void);
// 声明 eeprom.c 中的底层验证函数
extern int8_t EEPROM_Check_Temp_Pwd(const char* input_pwd);
bool check_temp_pwd(const char* input);
extern volatile bool is_screen_on;
extern uint32_t screen_wake_tick;


/* ============================================================ */
/* UI 状态机定义                           */
/* ============================================================ */
typedef enum {
    UI_STATE_NORMAL,             // 正常开门模式
    UI_STATE_SAFE_PWD,           // 安全模式：输密码阶段
    UI_STATE_SAFE_FP,            // 安全模式：刷指纹阶段
    UI_STATE_ADMIN,              // 管理员主菜单
    UI_STATE_CHANGE_PWD,         
    UI_STATE_ENROLL_FP,          
    UI_STATE_DEL_FP,             
    UI_STATE_EDIT_ADMIN,         
    UI_STATE_CHANGE_ADMIN_PWD,
	UI_STATE_CARD_SETUP	
} UI_State_t;

volatile uint8_t g_safe_mode = 0; // 0:普通模式, 1:安全模式
static UI_State_t current_ui_state = UI_STATE_NORMAL;
static uint16_t current_enrolling_fp_id = 0; // 用于记忆当前正在录入的指纹ID

/* --- 管理员主菜单键盘布局 --- */
static const char * admin_map[] = {
	"修改密码", "\n",
    "录入指纹", "\n",
    "删除指纹", "\n",
	"门禁卡设置", "\n",
	"WiFi配网", "\n",
    "管理员设置（指纹ID:0）", "\n",
	"安全模式", "\n",
    "退出", ""
};
/* --- 修改管理员信息的子菜单键盘布局 --- */
static const char * admin_info_map[] = {
	"管理员密码", "\n",
    "管理员指纹", "\n",
    "返回", ""
};

/* ============================================================ */

/* --- UI 对象句柄 --- */
static lv_obj_t * ta_pwd;       // 密码输入框
static lv_obj_t * kb_btnm;      // 数字键盘矩阵
static lv_obj_t * lbl_tip;      // 提示标签
static lv_obj_t * lbl_time; // 右上角的时钟标签
static lv_obj_t * admin_kb_btnm; //管理员专属键盘矩阵
static lv_obj_t * unlock_overlay = NULL;// 开锁成功遮罩层句柄
static lv_obj_t * scr_card_setup = NULL; 
static lv_obj_t * lbl_card_status = NULL;

extern lv_obj_t * scr_admin_menu; // 确保你能切回管理员菜单
lv_obj_t * scr_main = NULL;
// 引入外部的 RTC 句柄
extern RTC_HandleTypeDef hrtc;

/* --- 系统状态变量 --- */
static int error_count = 0;           // 当前错误计数
static bool is_system_locked = false; // 系统是否处于锁定状态
static int countdown_seconds = 0;     // 锁定倒计时剩余秒数

/* --- 定时器句柄 --- */
static lv_timer_t * reset_timer = NULL;   // 成功后的自动复位定时器
static lv_timer_t * lockout_timer = NULL; // 错误锁定的倒计时定时器

/* --- 键盘布局定义 --- */
static const char * btnm_map[] = {
    "1", "2", "3", "\n",
    "4", "5", "6", "\n",
    "7", "8", "9", "\n",
    "删除", "0", "确认", ""
};

/* ============================================================ */
/* 开锁成功 10 秒遮罩层功能                   */
/* ============================================================ */
void ui_show_unlock_overlay(void)
{
    if(unlock_overlay == NULL) {
        unlock_overlay = lv_obj_create(lv_scr_act());
        lv_obj_set_size(unlock_overlay, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(unlock_overlay, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(unlock_overlay, LV_OPA_80, 0); // 80%黑色半透明
        lv_obj_clear_flag(unlock_overlay, LV_OBJ_FLAG_SCROLLABLE);
        
        lv_obj_t * icon = lv_label_create(unlock_overlay);
        lv_label_set_text(icon, LV_SYMBOL_OK "开锁成功");
        lv_obj_set_style_text_font(icon, &my_font_chinese_28, 0);
        lv_obj_set_style_text_color(icon, lv_palette_main(LV_PALETTE_GREEN), 0);
        lv_obj_center(icon);
        
        lv_refr_now(NULL); // 强制立刻刷新屏幕
    }
}

void ui_hide_unlock_overlay(void)
{
    if(unlock_overlay != NULL) {
        lv_obj_del(unlock_overlay);
        unlock_overlay = NULL;
    }
}


/* ============================================================ */
/* 核心功能函数                           */
/* ============================================================ */

/**
 * @brief 全局彻底复位函数
 * @note  调用场景：开锁成功超时、锁定倒计时结束、上电初始化。
 * 它会清除所有状态，让系统回到最初始的样子。
 */
void ui_reset_global(void)
{
    ui_hide_unlock_overlay();
    if(ta_pwd) {
        lv_textarea_set_text(ta_pwd, "");
        lv_textarea_set_password_mode(ta_pwd, true); 
        lv_obj_clear_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN); 
    }
    
    // 永远恢复提示词为正常字体和居中靠上的排版
    if(lbl_tip) {
		lv_obj_set_width(lbl_tip, LV_SIZE_CONTENT);
        lv_obj_set_style_text_font(lbl_tip, &my_font_chinese_28, 0);
        lv_obj_align(lbl_tip, LV_ALIGN_TOP_MID, 0, 50);
    }
    
    HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_SET);
    error_count = 0;
    is_system_locked = false;
    countdown_seconds = 0;

    if(reset_timer) { lv_timer_del(reset_timer); reset_timer = NULL; }
    if(lockout_timer) { lv_timer_del(lockout_timer); lockout_timer = NULL; }

    /* === 核心：根据全局安全状态设置背色与 UI === */
    if (g_safe_mode) {
        current_ui_state = UI_STATE_SAFE_PWD; // 进入安全模式密码阶段
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0xE0FFE0), 0); // 设置浅绿色背景
        if(lbl_tip) {
            lv_label_set_text(lbl_tip, "安全模式：请输入密码");
            lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
        }
    } else {
        current_ui_state = UI_STATE_NORMAL;
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0xFFFFFF), 0); // 恢复白底
        if(lbl_tip) {
            lv_label_set_text(lbl_tip, "请输入密码");
            lv_obj_set_style_text_color(lbl_tip, lv_color_black(), 0);
        }
    }
    
    if(kb_btnm) {
        lv_obj_clear_state(kb_btnm, LV_STATE_DISABLED);
        lv_obj_clear_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);      
        lv_btnmatrix_set_selected_btn(kb_btnm, LV_BTNMATRIX_BTN_NONE); 
    }
    if(admin_kb_btnm) {
        lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
        lv_btnmatrix_set_map(admin_kb_btnm, admin_map); 
        lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE); 
    }
}

/**
 * @brief  向外部提供的接口：显示开锁成功信息
 * @note   被 freertos.c 中的密码或指纹正确逻辑调用
 */
void ui_show_unlock_success(void)
{
    if (lbl_tip) {
        lv_label_set_text(lbl_tip, "开锁成功！");
        // 设置文字为绿色
        lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_GREEN), 0);
    }
}

/**
 * @brief 进入休眠模式 (30秒无操作息屏时调用)
 * @note  关键逻辑：它只清空敏感的密码输入，但【绝对保留】错误计数和锁定状态。
 * 这防止了用户通过等待30秒来重置错误次数。
 */
void ui_enter_sleep_mode(void)
{
   // 1. 如果当前不在“正常开门模式”（比如在次级菜单、录指纹、刷卡设置）
    if (current_ui_state != UI_STATE_NORMAL) {
        AS608_Cancel_Enroll(); // 强制打断底层可能正在进行的指纹录入状态
        
        // 【核心修复】：如果熄屏时处于独立的刷卡设置界面，强制加载回主界面，并打断底层的刷卡等待
        if (scr_main != NULL && lv_scr_act() != scr_main) {
            lv_scr_load(scr_main);
            extern volatile uint8_t g_rfid_work_mode;
            g_rfid_work_mode = 0; // 强制退出底层读卡模式
        }
        
        ui_reset_global();     // 彻底全局复位！
    } 
    else {
        // 2. 如果本来就是正常模式，只清空密码框保护隐私
        if(ta_pwd) lv_textarea_set_text(ta_pwd, "");
        
        // 只有在 "没有锁定" 且 "错误计数为0" 时，才恢复默认提示
        if(!is_system_locked && error_count == 0 && lbl_tip) {
            lv_label_set_text(lbl_tip, "请输入密码");
            lv_obj_set_style_text_color(lbl_tip, lv_color_black(), 0);
        }
    }
    
    // 3. 杀掉 "成功自动复位" 定时器
    if(reset_timer) { lv_timer_del(reset_timer); reset_timer = NULL; }
    
    printf("UI: Sleep Mode (Incomplete operations aborted).\n");
}

/* ============================================================ */
/* 内部逻辑回调                           */
/* ============================================================ */

/* 锁定倒计时回调 (每1秒触发一次) */
static void lockout_tick_callback(lv_timer_t * timer)
{
    countdown_seconds--;

    if(countdown_seconds <= 0)
    {
        // 倒计时结束，执行彻底复位，解锁系统
        ui_reset_global();
    }
    else
    {
        // 倒计时未结束，刷新屏幕提示
        // 即使屏幕黑了，更新文本也是安全的，下次亮屏直接看到最新时间
        char buf[64];
        if(countdown_seconds < 60) {
            sprintf(buf, "已锁定！请等待 %d秒", countdown_seconds);
        } else {
            int min = countdown_seconds / 60;
            int sec = countdown_seconds % 60;
            sprintf(buf, "已锁定！请等待 %02d:%02d", min, sec);
        }
        lv_label_set_text(lbl_tip, buf);
    }
}


/* 执行开锁动作 (修复日志写死 Bug，接收动态方式和ID) */
static void Action_Unlock_Success(const char* method, uint16_t id)
{
    ui_show_unlock_success();
    // 成功一次，错误计数清零
    error_count = 0;
    
	System_Report_Event("unlock", method, id, "Unlock Success"); // 记录动态开锁成功日志
	
    // 开锁期间直接将键盘设为“禁用状态”
    // 这样 LVGL 会从底层彻底屏蔽并丢弃这段时间内的所有触摸缓冲！
    if(kb_btnm) {
        lv_obj_add_state(kb_btnm, LV_STATE_DISABLED);
    }
	/* 请求播放成功语音 */
    g_voice_prompt = 1;
}

/* 执行密码错误动作 */
static void Action_Password_Error(void)
{
    error_count++;
    lv_textarea_set_text(ta_pwd, ""); // 清空输入框

    if(error_count >= MAX_ERROR_COUNT)
    {
        /* === 触发锁定逻辑 === */
        is_system_locked = true;

        // 计算秒数
        countdown_seconds = LOCKOUT_TIME_MS / 1000;
		// 记录安全告警日志到 SD 卡和云端！
        System_Report_Event("alarm", "pwd", 0, "Multiple password failures. System locked.");
        // 立即显示锁定信息
        char buf[64];
        if(countdown_seconds < 60) sprintf(buf, "已锁定！请等待 %d秒", countdown_seconds);
        else sprintf(buf, "已锁定！请等待 %02d:%02d", countdown_seconds/60, countdown_seconds%60);
        
        lv_label_set_text(lbl_tip, buf);
        lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);

        // 禁用键盘
        lv_obj_add_state(kb_btnm, LV_STATE_DISABLED);

        // 启动倒计时定时器 (1000ms 周期)
        if(lockout_timer) lv_timer_del(lockout_timer);
        lockout_timer = lv_timer_create(lockout_tick_callback, 1000, NULL);
		/* 请求播放锁定语音 */
        g_voice_prompt = 3;
	}
    else
    {
        /* === 普通错误提示 === */
        char buf[64];
        sprintf(buf, "密码错误！重试 (%d/%d)", error_count, MAX_ERROR_COUNT);
        lv_label_set_text(lbl_tip, buf);
        lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_ORANGE), 0);
		/* 请求播放普通错误语音 */
        g_voice_prompt = 2;
	}
}

/* 按钮点击事件处理 */
static void btnm_event_handler(lv_event_t * e)
{
	if (!g_system_ready) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * obj = lv_event_get_target(e);

    /* ==================================================
       1. 处理按下瞬间 (PRESSED) 的蜂鸣器反馈
       ================================================== */
    if (code == LV_EVENT_PRESSED) 
    {
       static uint32_t last_beep_time = 0;
        
        // 防卡死：必须是亮屏状态，且距离上次滴声超过 100ms，才允许响！
        if(!is_system_locked && is_screen_on && (HAL_GetTick() - last_beep_time > 100)) {
            last_beep_time = HAL_GetTick();
            Buzzer_Beep_IT(50); 
        }
        return; // 响完直接返回，不执行后面的业务逻辑
    }

    /* ==================================================
       2. 只在点击完成（抬手 CLICKED）时处理
       ================================================== */
    if (code == LV_EVENT_CLICKED) 
    {
        const char * txt = lv_btnmatrix_get_btn_text(obj, lv_btnmatrix_get_selected_btn(obj));
        const char * input = lv_textarea_get_text(ta_pwd); 

        if(is_system_locked) return;
        if(lbl_tip && strcmp(lv_label_get_text(lbl_tip), "开锁成功！") == 0) return;
        if(txt == NULL) return;
        if(reset_timer) { lv_timer_del(reset_timer); reset_timer = NULL; }

        /* ==================================================
           状态 2：【管理员主菜单】选项点击处理
           ================================================== */
        if (current_ui_state == UI_STATE_ADMIN) 
        {
            if (strcmp(txt, "修改密码") == 0) {
                current_ui_state = UI_STATE_CHANGE_PWD;
                if(admin_kb_btnm) lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(kb_btnm) lv_obj_clear_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(ta_pwd) {
                    lv_obj_clear_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN);
                    lv_textarea_set_password_mode(ta_pwd, true); 
                    lv_textarea_set_text(ta_pwd, ""); 
                }
                lv_label_set_text(lbl_tip, "请输入新密码");
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_BLUE), 0);
            } 
            else if (strcmp(txt, "录入指纹") == 0) {
                // 通过底层指令寻找真正的空闲 ID
                uint16_t next_fp_id = AS608_Get_Empty_ID(); 
                
                // 安全拦截：如果返回 0xFFFF，说明 300 个位置已经全满了
                if (next_fp_id == 0xFFFF) { 
                    lv_label_set_text(lbl_tip, "指纹库已满！");
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
                    lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE);
                    return; 
                }

                current_ui_state = UI_STATE_ENROLL_FP;
                if(admin_kb_btnm) lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(kb_btnm) lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(ta_pwd) lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN);
                
                AS608_Start_Enroll(next_fp_id);
                current_enrolling_fp_id = next_fp_id;
				
				lv_obj_set_width(lbl_tip, 400); 
                lv_obj_set_style_text_align(lbl_tip, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_set_style_text_font(lbl_tip, &my_font_chinese_28, 0); 
                lv_obj_align(lbl_tip, LV_ALIGN_CENTER, 0, -50);
				
                char buf[64];
                sprintf(buf, "ID:%d\n---\n请按压指纹", next_fp_id);
                lv_label_set_text(lbl_tip, buf);
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_BLUE), 0);
            }
            else if (strcmp(txt, "删除指纹") == 0) {
                current_ui_state = UI_STATE_DEL_FP;
                if(admin_kb_btnm) lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(kb_btnm) lv_obj_clear_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(ta_pwd) {
                    lv_obj_clear_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN);
                    lv_textarea_set_password_mode(ta_pwd, false); // 显示数字明文
                    lv_textarea_set_text(ta_pwd, ""); 
                }
                lv_label_set_text(lbl_tip, "请输入要删除的指纹ID");
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_ORANGE), 0);
            }
			else if (strcmp(txt, "门禁卡设置") == 0) {
                current_ui_state = UI_STATE_CARD_SETUP;
                ui_create_card_setup_screen(); // 创建卡片设置界面
				if (lbl_card_status) {
                    lv_label_set_text(lbl_card_status, "请选择操作");
                    lv_obj_set_style_text_color(lbl_card_status, lv_palette_main(LV_PALETTE_BLUE), 0);
                }
                lv_scr_load(scr_card_setup);   // 切换到卡片设置界面
            }
			else if(strcmp(txt, "WiFi配网") == 0){
				printf("Action: Enter WiFi Setup Mode...\r\n");
				g_start_wifi_ap = 1; // 抛出标志位，让主任务去慢慢处理
					
			}
            else if (strcmp(txt, "管理员设置（指纹ID:0）") == 0) {
                // 进入二级菜单，动态切换键盘布局
                current_ui_state = UI_STATE_EDIT_ADMIN;
                lv_btnmatrix_set_map(admin_kb_btnm, admin_info_map); 
                lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE);
				lv_obj_set_size(admin_kb_btnm, 440, 260);
                lv_label_set_text(lbl_tip, "--- 管理员设置 ---");
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_ORANGE), 0);
            }
			else if (strcmp(txt, "安全模式") == 0) {
                g_safe_mode = 1;
                WIFI_Upload_JSON("{\"type\":\"safe_mode_status\",\"state\":\"on\"}");
                ui_reset_global(); // 复位函数会自动处理变绿和状态切换
                return;
            }
            else if (strcmp(txt, "退出") == 0) {
                ui_reset_global(); 
            }
            return; 
        }

        /* ==================================================
           状态 5：【修改管理员信息】二级菜单点击处理
           ================================================== */
        if (current_ui_state == UI_STATE_EDIT_ADMIN)
        {
            if (strcmp(txt, "管理员密码") == 0) {
                current_ui_state = UI_STATE_CHANGE_ADMIN_PWD;
                if(admin_kb_btnm) lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(kb_btnm) lv_obj_clear_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(ta_pwd) {
                    lv_obj_clear_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN);
                    lv_textarea_set_password_mode(ta_pwd, true);
                    lv_textarea_set_text(ta_pwd, ""); 
                }
                lv_label_set_text(lbl_tip, "请输入新管理员密码");
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
            }
            else if (strcmp(txt, "管理员指纹") == 0) {
                current_ui_state = UI_STATE_ENROLL_FP;
                if(admin_kb_btnm) lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(kb_btnm) lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                if(ta_pwd) lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN);
                
                AS608_Start_Enroll(0); // 强行指定为 0 号位
                current_enrolling_fp_id = 0;
                // 管理员指纹制居中3行大字体
                lv_obj_set_width(lbl_tip, 400); 
                lv_obj_set_style_text_align(lbl_tip, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_set_style_text_font(lbl_tip, &my_font_chinese_28, 0); 
                lv_obj_align(lbl_tip, LV_ALIGN_CENTER, 0, -50);

                lv_label_set_text(lbl_tip, "管理员指纹\n---\n请按压指纹");
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
            }
            else if (strcmp(txt, "返回") == 0) {
                // 退回上一级菜单
                current_ui_state = UI_STATE_ADMIN;
                lv_btnmatrix_set_map(admin_kb_btnm, admin_map); // 切回主菜单布局
                lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE);  
                lv_obj_set_size(admin_kb_btnm, 440, 620);
                // 直接从模块读取真实指纹总数 (不包含管理员)
                uint16_t total_fps = AS608_Get_Valid_Template_Num();
                char buf[64];
                sprintf(buf, "管理员菜单 (指纹共: %d)", total_fps);
                lv_label_set_text(lbl_tip, buf);
                lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_BLUE), 0);
            }
            return;
        }

        /* ==================================================
           状态 1/3/4/6：键盘输入(Del / OK) 与普通字符输入
           ================================================== */
        if(strcmp(txt, "删除") == 0) 
        {
            lv_textarea_del_char(ta_pwd);
            if(current_ui_state == UI_STATE_NORMAL && error_count == 0 && strlen(lv_textarea_get_text(ta_pwd)) == 0) {
                 lv_label_set_text(lbl_tip, "请输入密码");
                 lv_obj_set_style_text_color(lbl_tip, lv_color_black(), 0);
            }
        }
        else if(strcmp(txt, "确认") == 0) 
        {
            if(strlen(input) == 0) return; 

            /* --- 模式 1：正常开门 --- */
            if (current_ui_state == UI_STATE_NORMAL) 
            {
                if(strcmp(input, g_admin_password) == 0) { 
                    current_ui_state = UI_STATE_ADMIN;
                    lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN); 
                    lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                    lv_obj_clear_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN);
					lv_obj_set_size(admin_kb_btnm, 440, 620);
                    uint16_t total_fps = AS608_Get_Valid_Template_Num();
                    char buf[64];
					sprintf(buf, "管理员菜单 (指纹共: %d)", total_fps);
                    lv_label_set_text(lbl_tip, buf);
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_BLUE), 0);
                } 
                else if(strcmp(input, g_current_password) == 0) {
                    Action_Unlock_Success("pwd", 0);
                    g_need_open_door = 1;
                } 
                else if (check_temp_pwd(input)) {
                    Action_Unlock_Success("tmp", 0); // 临时密码开锁
                    g_need_open_door = 1;
                }
                else {
                    Action_Password_Error();
                }
            } 
            /* --- 模式 2：安全模式密码阶段 --- */
            else if (current_ui_state == UI_STATE_SAFE_PWD) 
            {
                if(strcmp(input, g_admin_password) == 0) { 
                    // 输入管理员密码：关闭安全模式！
                    g_safe_mode = 0;
                    WIFI_Upload_JSON("{\"type\":\"safe_mode_status\",\"state\":\"off\"}");
                    ui_reset_global(); 
                } 
                else if(strcmp(input, g_current_password) == 0) {
                    // 第一步验证成功，进入刷指纹等待阶段！(不发声，不开门)
                    current_ui_state = UI_STATE_SAFE_FP;
                    error_count = 0; // 重置错误计数给指纹用
                    lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN); // 隐藏键盘
                    lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN);  // 隐藏输入框
                    
                    // 放大字体并居中显示
                    lv_label_set_text(lbl_tip, "请验证指纹"); // 或者用 "验证指纹"
                    lv_obj_set_style_text_font(lbl_tip, &my_font_chinese_28, 0); 
                    lv_obj_align(lbl_tip, LV_ALIGN_CENTER, 0, -50); 
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_BLUE), 0);
                } 
                else {
                    Action_Password_Error();
                }
            }
            /* --- 模式 3：确认保存新密码 --- */
            else if (current_ui_state == UI_STATE_CHANGE_PWD) 
            {
                if(strlen(input) != 6) {
                    lv_label_set_text(lbl_tip, "密码必须是6位！");
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
                } else {
                    EEPROM_Save_Password(input);
                    EEPROM_Read_Password(g_current_password); 
                    
                    current_ui_state = UI_STATE_ADMIN;
                    lv_textarea_set_text(ta_pwd, "");
                    lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN); 
                    lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                    lv_obj_clear_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN); 
                    
                    lv_label_set_text(lbl_tip, "密码修改成功！");
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_GREEN), 0);
                    lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE);
                }
            }
            /* --- 模式 4：确认删除指纹 --- */
            else if (current_ui_state == UI_STATE_DEL_FP) 
            {
                uint16_t id_to_del = atoi(input);
                
                if (id_to_del == 0) {
                    lv_label_set_text(lbl_tip, "不能删除管理员(ID 0)！");
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
                    lv_textarea_set_text(ta_pwd, ""); 
                } else {
                    AS608_Send_DeleteChar(id_to_del, 1);
                    System_Report_Event("del_fp", "admin", id_to_del, "Admin Deleted FP");// 指纹删除后，投递日志通知阿里云同步删库！
                    current_ui_state = UI_STATE_ADMIN;
                    lv_textarea_set_text(ta_pwd, "");
                    lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN); 
                    lv_textarea_set_password_mode(ta_pwd, true);
                    lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                    lv_obj_clear_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN); 
                    
                    // 删除后，重新从硬件获取指纹总数
                    uint16_t total_fps = AS608_Get_Valid_Template_Num();
                    char buf[64];
                    sprintf(buf, "已删除 ID:%d (剩余指纹: %d)", id_to_del, total_fps);
                    lv_label_set_text(lbl_tip, buf);
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_GREEN), 0);
                    
                    lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE);
                }
            }
            /* --- 模式 6：确认保存管理员密码 --- */
            else if (current_ui_state == UI_STATE_CHANGE_ADMIN_PWD)
            {
                if(strlen(input) != 6) {
                    lv_label_set_text(lbl_tip, "密码必须是6位！");
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
                } else {
                    EEPROM_Save_Admin_Password(input);
                    EEPROM_Read_Admin_Password(g_admin_password); 
                    
                    current_ui_state = UI_STATE_ADMIN;
                    lv_btnmatrix_set_map(admin_kb_btnm, admin_map); // 切回主菜单按键布局
                    lv_obj_set_size(admin_kb_btnm, 440, 620);
					lv_textarea_set_text(ta_pwd, "");
                    lv_obj_add_flag(ta_pwd, LV_OBJ_FLAG_HIDDEN); 
                    lv_obj_add_flag(kb_btnm, LV_OBJ_FLAG_HIDDEN);
                    lv_obj_clear_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN); 
                  
                    uint16_t total_fps = AS608_Get_Valid_Template_Num();
                    char buf[64];
                    sprintf(buf, "管理员密码修改成功！(指纹共: %d)", total_fps);
                    lv_label_set_text(lbl_tip, buf);
                    lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_GREEN), 0);
                    
                    lv_btnmatrix_set_selected_btn(admin_kb_btnm, LV_BTNMATRIX_BTN_NONE);
                }
            }
        }
        else 
        {
            // 数字字符输入
            lv_textarea_add_text(ta_pwd, txt);
        }
    } 
} 

/* 专门处理锁定期间触摸屏幕的事件 */
static void screen_touch_cb(lv_event_t * e) {
    static uint32_t last_voice_tick = 0;
    
    // 只有在系统锁定，且屏幕亮着的时候才处理
    if (ui_is_system_locked() && is_screen_on) {
        
        // 核心拦截：如果距离屏幕亮起的时间不足 500ms，说明这是用于“唤醒”的那次触摸，直接闭嘴！
        if (HAL_GetTick() - screen_wake_tick > 500) {
            
            // 防止手指一直按在屏幕上疯狂复读，加入 2 秒冷却期
            if (HAL_GetTick() - last_voice_tick > 2000) {
                g_voice_prompt = 3; // 播报 wait.mp3
                last_voice_tick = HAL_GetTick();
            }
        }
    }
}

//LVGL 定时器回调函数（专门用来刷新屏幕上的时间）
static void ui_update_time_cb(lv_timer_t * timer)
{
    RTC_TimeTypeDef sTime;
    RTC_DateTypeDef sDate;

    // 获取时间和日期
    HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);

    // 格式化为字符串，例如："2026-02-18  20:00" (我们不显示秒，不然屏幕一直疯狂刷新)
    char buf[32];
    sprintf(buf, "20%02d-%02d-%02d  %02d:%02d", 
            sDate.Year, sDate.Month, sDate.Date, 
            sTime.Hours, sTime.Minutes);

    // 更新到标签上
    if(lbl_time) {
        lv_label_set_text(lbl_time, buf);
    }
	ui_update_wifi_status(g_wifi_connected);
}
/* ============================================================ */
/* 外部调用接口 (供 freertos.c 使用)                              */
/* ============================================================ */

/**
 * @brief 获取系统当前是否处于锁定状态
 */
bool ui_is_system_locked(void)
{
    return is_system_locked;
}

/**
 * @brief 统一处理解锁结果（密码和指纹共用）
 * @param is_success true: 识别成功, false: 识别失败
 * @param fp_id      识别成功的指纹ID (密码填0即可)
 */
void ui_handle_unlock_result(bool is_success, uint16_t fp_id)
{
    if(is_system_locked) return;

    if(is_success) {
        if (current_ui_state == UI_STATE_SAFE_FP) {
            Action_Unlock_Success("pAf", fp_id); // 安全模式成功，日志记录 pAf
        } else {
            Action_Unlock_Success("fp", fp_id);  // 普通模式成功
        }
		g_need_open_door = 1;
    } else {
        Action_Password_Error();
    }
}
bool ui_is_fp_allowed(void) {
    if (g_start_wifi_ap == 1) return true; // 配网模式下允许开锁
    return (current_ui_state == UI_STATE_NORMAL || 
            current_ui_state == UI_STATE_ENROLL_FP || 
            current_ui_state == UI_STATE_SAFE_FP);
}

// 【新增】：刷卡与远程开锁的安全拦截器
bool ui_is_unlock_allowed(void)
{
    if (g_start_wifi_ap == 1) return true; // 配网模式下允许开锁
    // 只有在主界面和安全模式指纹页面允许开锁，其余所有管理员菜单强制拦截
    return (current_ui_state == UI_STATE_NORMAL || current_ui_state == UI_STATE_SAFE_FP);
}
/**
 * @brief 更新指纹录入状态提示
 * @param step 0:按下手指, 1:抬起再次按下, 2:录入成功, 3:录入失败
 */
void ui_show_enroll_msg(uint8_t step)
{
    if(!lbl_tip) return;
	char buf[64];
    switch(step) {
        case 0:
            lv_label_set_text(lbl_tip, "录入指纹\n---\n请按手指");
            lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_BLUE), 0);
            break;
        case 1:
            if (current_enrolling_fp_id == 0) {
                lv_label_set_text(lbl_tip, "管理员指纹\n---\n抬起并再次按压");
            } else {
                sprintf(buf, "ID:%d\n---\n抬起并再次按压", current_enrolling_fp_id);
                lv_label_set_text(lbl_tip, buf);
            }
            lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_ORANGE), 0);
            break;
        case 2:
            lv_label_set_text(lbl_tip, "录入成功！\n---\n已保存");
            lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_GREEN), 0);
            break;
        case 3:
            lv_label_set_text(lbl_tip, "录入失败！\n---\n请重试");
            lv_obj_set_style_text_color(lbl_tip, lv_palette_main(LV_PALETTE_RED), 0);
            break;
    }
}

/**
 * @brief 判断系统当前是否处于正常的开门模式
 * @return true: 在开门模式; false: 在管理员菜单或录入模式
 */
bool ui_is_in_normal_mode(void)
{
    return (current_ui_state == UI_STATE_NORMAL);
}

/* 更新颜色的函数： */
void ui_update_wifi_status(bool connected)
{
    if (lbl_wifi_icon) {
        if (connected) {
            // 连接成功，变成亮蓝色 (或者你喜欢的绿色 LV_PALETTE_GREEN)
            lv_obj_set_style_text_color(lbl_wifi_icon, lv_palette_main(LV_PALETTE_BLUE), 0);
        } else {
            // 断开连接，恢复暗灰色
            lv_obj_set_style_text_color(lbl_wifi_icon, lv_color_hex(0x666666), 0);
        }
    }
}

/**
 * @brief 创建全黑的开机启动屏
 */
void ui_create_boot_screen(void)
{
    boot_overlay = lv_obj_create(lv_scr_act());
    lv_obj_set_size(boot_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(boot_overlay, lv_color_black(), 0);
    lv_obj_clear_flag(boot_overlay, LV_OBJ_FLAG_SCROLLABLE);

    // 中间的图标（这里用 LVGL 自带的 HOME 符号代替门）
    lv_obj_t * icon = lv_label_create(boot_overlay);
    lv_label_set_text(icon, LV_SYMBOL_HOME " Smart Lock"); 
    lv_obj_set_style_text_font(icon, &my_font_chinese_28, 0);
    lv_obj_set_style_text_color(icon, lv_color_white(), 0);
    lv_obj_center(icon);

    // 下方的提示文字
    lv_obj_t * label = lv_label_create(boot_overlay);
    lv_label_set_text(label, "系统初始化中...");
    lv_obj_set_style_text_color(label, lv_color_hex(0x888888), 0);
    lv_obj_align_to(label, icon, LV_ALIGN_OUT_BOTTOM_MID, 0, 20);

    lv_refr_now(NULL); // 强制立刻刷新屏幕
}

/**
 * @brief 移除开机启动屏
 */
void ui_remove_boot_screen(void)
{
    if (boot_overlay) {
        lv_obj_del(boot_overlay);
        boot_overlay = NULL;
    }
}

/* ============================================================ */
/* 初始化函数                           */
/* ============================================================ */

void ui_lock_init(void)
{
		// 校验EEPROM并把密码读到 g_current_password 中
    EEPROM_Init_Password();
	EEPROM_Init_Temp_Pwds();
    EEPROM_Read_Password(g_current_password);
		// 读取管理员密码
	EEPROM_Read_Admin_Password(g_admin_password); 
	EEPROM_Init_Safe_Mode();
	g_safe_mode = EEPROM_Read_Safe_Mode();
	// 开机自动清理已经过期的临时密码 (主动腾出槽位)
    
    uint32_t current_ts = Get_Unix_Time(); 
    uint8_t need_save = 0;
    
    for (int i = 0; i < MAX_TEMP_PWDS; i++) {
        // 如果密码有效，但当前绝对秒数已经超过了它的过期秒数
        if (g_temp_pwds[i].valid == 1 && current_ts > g_temp_pwds[i].expire_days) {
            g_temp_pwds[i].valid = 0; 
            need_save = 1;
        }
    }
    // 如果有清理动作，固化到 EEPROM 中
    if (need_save) {
        EEPROM_Save_Temp_Pwds(); 
    }
    printf("Admin Password is: %s\r\n", g_admin_password);
	
    printf("UI: Current Unlock Password is: %s\r\n", g_current_password);
    lv_obj_t * scr = lv_scr_act();

    /* 1. 提示标签 (大字体 28) */
    lbl_tip = lv_label_create(scr);
    lv_label_set_text(lbl_tip, "请输入密码");
    lv_obj_set_style_text_font(lbl_tip, &my_font_chinese_28, 0);
    lv_obj_align(lbl_tip, LV_ALIGN_TOP_MID, 0, 50);

    /* 2. 密码输入框 (超大字体 48) */
    ta_pwd = lv_textarea_create(scr);
    lv_textarea_set_one_line(ta_pwd, true);
    lv_textarea_set_password_mode(ta_pwd, true);
    lv_textarea_set_max_length(ta_pwd, 6);
    lv_obj_set_width(ta_pwd, 400); // 宽一点
    lv_obj_set_style_text_font(ta_pwd, &lv_font_montserrat_48, 0);
    lv_obj_align(ta_pwd, LV_ALIGN_TOP_MID, 0, 100);

    /* 3. 键盘矩阵 (超大字体 48) */
    kb_btnm = lv_btnmatrix_create(scr);
    lv_btnmatrix_set_map(kb_btnm, btnm_map);
    lv_obj_set_size(kb_btnm, 440, 420); // 占据下半屏
    lv_obj_align(kb_btnm, LV_ALIGN_BOTTOM_MID, 0, -20);
    // 设置按钮字体
    lv_obj_set_style_text_font(kb_btnm, &my_font_chinese_28, LV_PART_ITEMS);
    // 增加按钮间隙
    lv_obj_set_style_pad_gap(kb_btnm, 15, LV_PART_MAIN);
	lv_obj_add_event_cb(kb_btnm, kb_draw_part_cb, LV_EVENT_DRAW_PART_BEGIN, NULL);
		
		/* === 3.5 创建管理员专属键盘 (默认隐藏) === */
    admin_kb_btnm = lv_btnmatrix_create(scr);
    lv_btnmatrix_set_map(admin_kb_btnm, admin_map);
    lv_obj_set_size(admin_kb_btnm, 440, 620); 
    lv_obj_align(admin_kb_btnm, LV_ALIGN_BOTTOM_MID, 0, -5);
    lv_obj_set_style_text_font(admin_kb_btnm, &my_font_chinese_28, LV_PART_ITEMS);
    lv_obj_set_style_pad_gap(admin_kb_btnm, 15, LV_PART_MAIN);
	
	lv_obj_add_event_cb(admin_kb_btnm, btnm_event_handler, LV_EVENT_ALL, NULL);
    lv_obj_add_flag(admin_kb_btnm, LV_OBJ_FLAG_HIDDEN); // 初始状态设为隐藏

    // 注册事件
	lv_obj_add_event_cb(kb_btnm, btnm_event_handler, LV_EVENT_ALL, NULL);
		
		/* ================创建时间显示 ==================== */
    
    /* 4. 右上角时间标签 */
    lbl_time = lv_label_create(scr);
    lv_label_set_text(lbl_time, "time"); // 初始占位文本
    
    // 设置字体：这里用了 20 号字体。
    // 【重要提示】：如果编译报错说找不到 lv_font_montserrat_20，
    // 请打开 lv_conf.h 文件，搜索 LV_FONT_MONTSERRAT_20，把它后面的 0 改成 1 即可！
    lv_obj_set_style_text_font(lbl_time, &lv_font_montserrat_20, 0); 
    
    // 设置颜色为深灰色
    lv_obj_set_style_text_color(lbl_time, lv_color_hex(0x666666), 0); 
    
    // 对齐到右上角：X向左缩10像素，Y向下移10像素
    lv_obj_align(lbl_time, LV_ALIGN_TOP_RIGHT, -10, 10); 

    /* 5. 创建一个 LVGL 定时器，每隔 1000ms (1秒) 去读一次真实时间并刷新屏幕 */
    lv_timer_create(ui_update_time_cb, 1000, NULL);
	//  在顶层创建 WiFi 图标，确保不会被任何遮罩层挡住
    lbl_wifi_icon = lv_label_create(lv_layer_top());
    lv_label_set_text(lbl_wifi_icon, LV_SYMBOL_WIFI); // 使用 LVGL 内置的 WiFi 符号
    lv_obj_set_style_text_font(lbl_wifi_icon, &lv_font_montserrat_20, 0); 
    
    // 默认设置为暗灰色（未连接状态）
    lv_obj_set_style_text_color(lbl_wifi_icon, lv_color_hex(0x666666), 0); 
    
    // 对齐到左上角
    lv_obj_align(lbl_wifi_icon, LV_ALIGN_TOP_RIGHT, -450, 10);
	scr_main = lv_scr_act();
	// 全局屏幕触摸事件，用于锁定播报 ---
    lv_obj_add_event_cb(lv_scr_act(), screen_touch_cb, LV_EVENT_PRESSED, NULL);
    if(kb_btnm) {
        lv_obj_add_event_cb(kb_btnm, screen_touch_cb, LV_EVENT_PRESSED, NULL);
    }
}


// UI 层的临时密码核验包装函数 (直接调用底层，绝对安全)
bool check_temp_pwd(const char* input) {
    // 第一道防线：安全模式下，临时密码直接拒之门外
    if (g_safe_mode) return false; 
    
    // 第二道防线：直接调用 eeprom.c 中完美的验证逻辑！
    // 返回值 >= 0 说明验证通过，-1 说明错误或已过期被当场销毁
    if (EEPROM_Check_Temp_Pwd(input) >= 0) {
        return true;
    }
    
    return false;
}

/* ============================================================ */
/* 新增：卡片管理页面 (Card Setup)                              */
/* ============================================================ */
/*卡片设置句柄 */



// 引入工作模式变量
extern volatile uint8_t g_rfid_work_mode;


// 点击“覆盖”按钮的回调
static void btn_card_overwrite_cb(lv_event_t * e) {
	Buzzer_Beep_IT(50);
    uint8_t slot = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    g_rfid_work_mode = slot; // 设置为 1, 2 或 3
    lv_label_set_text_fmt(lbl_card_status, "等待中... 请刷卡以覆盖卡片 %d", slot);
}

// 点击“识别”按钮的回调
static void btn_card_identify_cb(lv_event_t * e) {
	Buzzer_Beep_IT(50);
    g_rfid_work_mode = 4; // 识别模式
    lv_label_set_text(lbl_card_status, "等待中... 请刷卡以识别");
}

// 点击“退出”按钮的回调
static void btn_card_exit_cb(lv_event_t * e) {
	Buzzer_Beep_IT(50);
    g_rfid_work_mode = 0; // 强制退回正常开门模式
    lv_label_set_text(lbl_card_status, "请选择操作"); // 复位提示文字
    current_ui_state = UI_STATE_ADMIN; // 恢复 UI 状态为管理员菜单
    
    // 返回管理员菜单
    if(scr_main != NULL) {
        lv_scr_load(scr_main);
    }
}

// 供 XH3650.c 调用的反馈函数 (刷卡后更新屏幕提示并播报语音)
void ui_rfid_feedback(uint8_t mode, int8_t result) {
    if(!lbl_card_status) return;
    
    if(mode >= 1 && mode <= 3) {
        lv_label_set_text_fmt(lbl_card_status, "成功！已保存至卡片 %d", mode);
        lv_obj_set_style_text_color(lbl_card_status, lv_palette_main(LV_PALETTE_GREEN), 0); // 【新增】成功变绿
       
    } 
    else if(mode == 4) {
        if(result >= 0) {
            lv_label_set_text_fmt(lbl_card_status, "成功：是卡片 %d", result + 1);
            lv_obj_set_style_text_color(lbl_card_status, lv_palette_main(LV_PALETTE_GREEN), 0); // 【新增】成功变绿
            
        } else {
            lv_label_set_text(lbl_card_status, "失败：未注册的卡片");
            lv_obj_set_style_text_color(lbl_card_status, lv_palette_main(LV_PALETTE_RED), 0); // 【新增】失败变红
           
        }
    }
}

// 创建卡片管理界面
void ui_create_card_setup_screen(void) {
    if (scr_card_setup != NULL) return; // 已经创建过就不再创建
    
    scr_card_setup = lv_obj_create(NULL);
    
    // 标题 (放大字体为 28)
    lv_obj_t * title = lv_label_create(scr_card_setup);
    lv_label_set_text(title, "门禁卡设置");
    lv_obj_set_style_text_font(title, &my_font_chinese_28, 0); 
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 50);

    // 循环创建 3 个卡槽文字和覆盖按钮
    for(int i = 0; i < 3; i++) {
        lv_obj_t * lbl = lv_label_create(scr_card_setup);
        lv_label_set_text_fmt(lbl, "卡片 %d", i + 1);
        lv_obj_set_style_text_font(lbl, &my_font_chinese_28, 0); // 【放大字体】
        lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 60, 180 + i * 110);    // 【增加行距，避免拥挤】

        lv_obj_t * btn = lv_btn_create(scr_card_setup);
        lv_obj_set_size(btn, 170, 60); // 【放大按钮尺寸】
        lv_obj_align(btn, LV_ALIGN_TOP_RIGHT, -60, 170 + i * 110);
        
        // 【修改按钮底色为浅灰色 E0E0E0】
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xE0E0E0), 0);
        
        lv_obj_add_event_cb(btn, btn_card_overwrite_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)(i + 1));
        
        lv_obj_t * btn_lbl = lv_label_create(btn);
        lv_label_set_text(btn_lbl, "覆盖写入");
        lv_obj_set_style_text_color(btn_lbl, lv_color_hex(0x333333), 0); // 【深色字】
        lv_obj_set_style_text_font(btn_lbl, &my_font_chinese_28, 0);  // 【放大字体】
        lv_obj_center(btn_lbl);
    }

    // 状态提示标签 (放大到 28)
    lbl_card_status = lv_label_create(scr_card_setup);
    lv_label_set_text(lbl_card_status, "请选择操作");
    lv_obj_set_style_text_font(lbl_card_status, &my_font_chinese_28, 0); 
    lv_obj_set_style_text_color(lbl_card_status, lv_palette_main(LV_PALETTE_BLUE), 0); 
    lv_obj_align(lbl_card_status, LV_ALIGN_BOTTOM_MID, 0, -130); // 稍微上提一点

    // 识别测试按钮 (Identify)
    lv_obj_t * btn_id = lv_btn_create(scr_card_setup);
    lv_obj_set_size(btn_id, 160, 60); // 【放大按钮尺寸】
    lv_obj_align(btn_id, LV_ALIGN_BOTTOM_LEFT, 40, -40);
    lv_obj_set_style_bg_color(btn_id, lv_color_hex(0xE0E0E0), 0); // 【浅灰底】
    lv_obj_add_event_cb(btn_id, btn_card_identify_cb, LV_EVENT_CLICKED, NULL);
    
    lv_obj_t * lbl_id = lv_label_create(btn_id);
    lv_label_set_text(lbl_id, "识别卡片");
    lv_obj_set_style_text_color(lbl_id, lv_color_hex(0x333333), 0); // 【深色字】
    lv_obj_set_style_text_font(lbl_id, &my_font_chinese_28, 0);  // 【放大字体】
    lv_obj_center(lbl_id);

    // 退出按钮 (Exit)
    lv_obj_t * btn_exit = lv_btn_create(scr_card_setup);
    lv_obj_set_size(btn_exit, 160, 60); // 【放大按钮尺寸】
    lv_obj_align(btn_exit, LV_ALIGN_BOTTOM_RIGHT, -40, -40);
    lv_obj_set_style_bg_color(btn_exit, lv_color_hex(0xE0E0E0), 0); // 【浅灰底】
    lv_obj_add_event_cb(btn_exit, btn_card_exit_cb, LV_EVENT_CLICKED, NULL);
    
    lv_obj_t * lbl_exit = lv_label_create(btn_exit);
    lv_label_set_text(lbl_exit, "退出");
    lv_obj_set_style_text_color(lbl_exit, lv_color_hex(0x333333), 0); // 【深色字】
    lv_obj_set_style_text_font(lbl_exit, &my_font_chinese_28, 0);  // 【放大字体】
    lv_obj_center(lbl_exit);
}

void ui_handle_card_unlock_result(bool is_success, uint8_t slot)
{
    if(is_system_locked) return;

    if(is_success) {
        // 开锁成功：触发系统统一成功逻辑 (传入方法 "card" 和 卡槽号)
        Action_Unlock_Success("card", slot); 
		g_need_open_door = 1;
    } else {
        // 开锁失败：触发系统统一失败逻辑 (累加错误次数，触发警报/锁定)
        Action_Password_Error();
    }
}
