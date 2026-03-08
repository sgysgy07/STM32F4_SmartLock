/**
 * @file lv_port_indev.c
 *
 */

/* 1. 启用文件 */
#if 1

/*********************
 * INCLUDES
 *********************/
#include "lv_port_indev.h"
#include "lvgl.h"
#include "main.h"      // 引入硬件控制 (用到 HAL_GPIO_WritePin)
#include <stdbool.h>   // 引入 bool 类型
#include "bsp_ili9806g_lcd.h"//控制背光

#define LCD_BL_ON   GPIO_PIN_SET  // 高电平(SET)   是 灭
#define LCD_BL_OFF  GPIO_PIN_RESET    // 低电平(RESET) 是 亮

/* 2. 引入外部变量 (你的 GT911 驱动里的变量) */
extern volatile int16_t gt911_current_x;
extern volatile int16_t gt911_current_y;
extern volatile uint8_t gt911_is_touched;

/* 3. 引入 freertos.c 中定义的屏幕状态全局变量 */
extern volatile bool is_screen_on;
extern void reset_lvgl_idle_time(void);
/*********************
 * DEFINES
 *********************/

/**********************
 * TYPEDEFS
 **********************/

/**********************
 * STATIC PROTOTYPES
 **********************/

static void touchpad_init(void);
static void touchpad_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data);

/**********************
 * STATIC VARIABLES
 **********************/
lv_indev_t * indev_touchpad;

// 用于防止唤醒屏幕时，手指没抬起导致的连续误触
static bool wait_for_release = false; 

/**********************
 * MACROS
 **********************/

/**********************
 * GLOBAL FUNCTIONS
 **********************/

void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_drv;

    /* 初始化触摸屏 */
    touchpad_init();

    /* 注册触摸设备 */
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = touchpad_read;
    indev_touchpad = lv_indev_drv_register(&indev_drv);
}

/**********************
 * STATIC FUNCTIONS
 **********************/

/*Initialize your touchpad*/
static void touchpad_init(void)
{
    /* 你的触摸屏已经在 main.c 或 freertos.c 初始化了，这里不用写 */
}

/* 核心函数：LVGL 会不断调用这个函数来获取触摸状态 */
static void touchpad_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data)
{
    if(gt911_is_touched == 1) {
        
        /* === 【核心：息屏唤醒防误触拦截】 === */
        if(!is_screen_on) {
            // 1. 点亮屏幕 (根据你 freertos.c 的逻辑，SET 是亮)
           ILI9806G_BackLed_Control(ENABLE);
            
            // 2. 更新状态为亮屏
            is_screen_on = true;
            
            // 3. 告诉 LVGL 屏幕活动了，强制重置 30秒 计时器
            lv_disp_trig_activity(NULL);
					
            
            // 4. 标记当前处于“刚唤醒”状态，必须等手指抬起
            wait_for_release = true; 
            
            // 5. 伪装成未按下状态，吞掉这次触摸
            data->state = LV_INDEV_STATE_REL;
            return; 
        }

        /* === 【防止唤醒拖拽误触】 === */
        if(wait_for_release) {
            // 如果屏幕已经亮了，但手指还没离开屏幕，继续吞掉触摸事件
            data->state = LV_INDEV_STATE_REL;
            return;
        }

        /* === 正常触摸逻辑 === */
        data->state = LV_INDEV_STATE_PR; // 按下状态

        // 正常读取坐标
        data->point.x = gt911_current_x;
        data->point.y = gt911_current_y;

    }
    else {
        // 手指松开了
        wait_for_release = false; // 解除“等待抬起”的锁定
        data->state = LV_INDEV_STATE_REL; // 松开状态
    }
}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif

