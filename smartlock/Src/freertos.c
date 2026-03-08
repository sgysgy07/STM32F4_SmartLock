/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "usart.h"
#include "gpio.h"
#include <string.h>
#include <stdio.h>
#include "bsp_ili9806g_lcd.h"
#include "palette.h"
#include "gt9xx.h"
#include "stepper.h" 
#include "as608.h" 
#include "buzzer.h"
#include "fatfs.h"       
#include "mp3Player.h"   
#include "ui_lock.h" 
#include <stdbool.h> 
#include "wifi.h"
#include "XH3650.h"

// LVGL 头文件
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"

#include "rtc.h"
#include "eeprom.h"
#include "logger.h"

LV_FONT_DECLARE(my_font_chinese_28);

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* 定义自动息屏时间 (30秒 = 30000毫秒) */
#define AUTO_OFF_TIME_MS  30000   

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
osThreadId defaultTaskHandle;
volatile bool is_screen_on = true;
uint32_t screen_wake_tick = 0; // 用于记录屏幕刚亮起的时间戳
extern char g_current_password[];
extern volatile uint8_t g_voice_prompt;

volatile uint8_t g_system_ready = 0; 
volatile uint8_t g_wifi_connected = 0;
extern volatile uint8_t g_has_pending_log;
volatile uint8_t g_sd_lock = 0;

/* === 指纹模块通信超时看门狗变量 === */
volatile uint8_t fp_is_waiting = 0;
uint32_t fp_send_tick = 0;

/*退出 AP 模式的标志位和 EXIT 按钮回调函数*/
volatile uint8_t g_exit_wifi_ap = 0;

volatile uint8_t g_door_state = 0; // 0:门关着, 1:门开着

/* USER CODE END Variables */
osThreadId defaultTaskHandle;

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
void Get_and_Print_RTC_Time(void);
extern void Sync_Offline_Logs(void);

extern volatile uint8_t g_start_wifi_ap;

// ==========================================
// 1. 网络与巴法云后台守护任务 
// ==========================================
volatile uint8_t g_wifi_ap_done = 0; 
lv_obj_t * wifi_overlay = NULL; 
volatile uint8_t g_trigger_ap_config = 0; 

extern void ui_update_wifi_status(bool connected);

void NetworkTask(void const * argument)
{
    if (WIFI_Sync_Time_From_Net()) {
        if (WIFI_Connect_Bemfa()) {
            g_wifi_connected = 1; 
        } else {
            g_wifi_connected = 0; 
        }
    } else {
        g_wifi_connected = 0; 
    }

    uint32_t last_ping_tick = HAL_GetTick();

    while(1) 
    {
        if (g_trigger_ap_config == 1) 
        {
            g_trigger_ap_config = 0; 
			g_wifi_connected = 0;
            ui_update_wifi_status(false); 
            WIFI_Start_AP_Config(); 
            if (WIFI_Sync_Time_From_Net()) {
                if (WIFI_Connect_Bemfa()) g_wifi_connected = 1; 
            } else {
                g_wifi_connected = 0;
            }
            g_wifi_ap_done = 1; 
            last_ping_tick = HAL_GetTick(); 
        }

        if (HAL_GetTick() - last_ping_tick > 30000) 
        {
            if (WIFI_Send_AT_Cmd("AT+CIPSEND=0,6\r\n", ">", 2000)) {
                if (WIFI_Send_AT_Cmd("ping\r\n", "cmd=0", 2000)) {
                    g_wifi_connected = 1; 
                } else {
                    g_wifi_connected = 0; 
                }
            } else {
                g_wifi_connected = 0; 
                printf("--- Ping Failed! Network offline. Trying to reconnect... ---\r\n");
                if (WIFI_Connect_Bemfa()) g_wifi_connected = 1; 
            }
            last_ping_tick = HAL_GetTick();
        }
        
        if (g_has_pending_log == 1) Execute_Pending_Log();
        if (g_wifi_connected == 1 && g_has_pending_log == 0) Sync_Offline_Logs();
        
        WIFI_Check_Bemfa_Cmd();
        osDelay(100); 
    }
}

// ==========================================
// 2. 音频播放相关任务与变量 
// ==========================================
osThreadId audioTaskHandle = NULL; 

void AudioPlayTask(void const * argument)
{
    uint8_t prompt_type = (uint8_t)((uint32_t)argument);
    
    while(1) {
        taskENTER_CRITICAL();
        if(g_sd_lock == 0) {
            g_sd_lock = 1; 
            taskEXIT_CRITICAL();
            break;
        }
        taskEXIT_CRITICAL();
        osDelay(10);
    }
    
   if (prompt_type == 1) {
        printf("Audio: 0:/ok.mp3\r\n");
        mp3PlayerDemo("0:/ok.mp3");     
    } else if (prompt_type == 2) {
        printf("Audio: 0:/no.mp3\r\n");
        mp3PlayerDemo("0:/no.mp3");     
    } else if (prompt_type == 3) {
        printf("Audio: 0:/wait.mp3\r\n");
        mp3PlayerDemo("0:/wait.mp3");   
    } else if (prompt_type == 4) {   
        printf("Audio: 0:/lock.mp3\r\n");
        mp3PlayerDemo("0:/lock.mp3");
    }
    g_sd_lock = 0; 
    
	extern osThreadId audioTaskHandle;
    audioTaskHandle = NULL;
    vTaskDelete(NULL); 
}
// ==========================================
// 3. ap模式退出任务
// ==========================================

static void ap_exit_btn_event_cb(lv_event_t * e) {
    if(lv_event_get_code(e) == LV_EVENT_CLICKED) {
        extern void Buzzer_Beep_IT(uint16_t time);
        Buzzer_Beep_IT(50); // 滴一声
        
        // 1. 获取被点击的 EXIT 按钮对象
        lv_obj_t * btn = lv_event_get_target(e);
        
        // 2. 禁用按钮状态（LVGL 会从底层阻断它的后续点击事件）
        lv_obj_add_state(btn, LV_STATE_DISABLED);
        
        // 3. 强行改变按钮背景色为灰色，给用户明确的视觉反馈
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x888888), 0);
        
        // 4. 获取按钮上的文字标签（它是按钮的第0个子对象），并修改提示文字
        lv_obj_t * label = lv_obj_get_child(btn, 0);
        if(label != NULL) {
            lv_label_set_text(label, "连接中...");
        }
        
        // 5. 抛出退出信号，让底层的 NetworkTask 去执行漫长的重连流程
        g_exit_wifi_ap = 1; 
    }
}
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void const * argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* GetIdleTaskMemory prototype (linked to static allocation support) */
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize );

/* GetTimerTaskMemory prototype (linked to static allocation support) */
void vApplicationGetTimerTaskMemory( StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize );

/* USER CODE BEGIN GET_IDLE_TASK_MEMORY */
static StaticTask_t xIdleTaskTCBBuffer;
static StackType_t xIdleStack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize )
{
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCBBuffer;
  *ppxIdleTaskStackBuffer = &xIdleStack[0];
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}
/* USER CODE END GET_IDLE_TASK_MEMORY */

/* USER CODE BEGIN GET_TIMER_TASK_MEMORY */
static StaticTask_t xTimerTaskTCBBuffer;
static StackType_t xTimerStack[configTIMER_TASK_STACK_DEPTH];

void vApplicationGetTimerTaskMemory( StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize )
{
  *ppxTimerTaskTCBBuffer = &xTimerTaskTCBBuffer;
  *ppxTimerTaskStackBuffer = &xTimerStack[0];
  *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}
/* USER CODE END GET_TIMER_TASK_MEMORY */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of defaultTask */
  osThreadDef(defaultTask, StartDefaultTask, osPriorityNormal, 0, 2048);
  defaultTaskHandle = osThreadCreate(osThread(defaultTask), NULL);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void const * argument)
{
  /* USER CODE BEGIN StartDefaultTask */
	
	HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_RESET); 
	is_screen_on = true; 
    
	uint32_t door_open_tick = 0;  
	uint32_t fp_cooldown_tick = 0;  
	uint8_t enroll_wait_reset = 0;   
	uint32_t enroll_finish_tick = 0;
	
	ILI9806G_Init();      
	GTP_Init_Panel();     
	lv_init();            
	lv_port_disp_init();  
	lv_port_indev_init(); 
	Init_RTC_Time();
	ui_lock_init(); 
	ui_create_boot_screen();
	Init_RTC_Time();
	
	AS608_Init();
	Buzzer_Init();
	osDelay(100);
	WIFI_Init();
    
	if (f_mount(&SDFatFS, (TCHAR const*)SDPath, 1) != FR_OK) 
    {
        printf("System Init: SD card mount failed!\r\n");
    } 
    else 
    {
        printf("System Init: SD card mounted successfully.\r\n");
    }
	
	extern volatile uint8_t fingerprint_touched_flag;
	extern volatile uint8_t g_abort_playback; 
    
	osThreadDef(NetTask, NetworkTask, osPriorityNormal, 0, 1024);
	osThreadCreate(osThread(NetTask), NULL);
    
    g_system_ready = 1;
    ui_remove_boot_screen();
  
  for(;;)
  {
      /* === 等待顶层数据解析与连贯任务指令 === */
      if(ulTaskNotifyTake(pdTRUE, 0) > 0) 
      {
         if(!ui_is_system_locked()) 
          {
              uint8_t fp_res = AS608_Check_And_Run_Logic();
              
              // 只要收到合法包（不管是发了什么指令），立刻关闭看门狗报警
              if (fp_res != 0 && fp_res != 0xFF) {
                  fp_is_waiting = 0; 
              }
              
              if(fp_res == 1) 
              {
                  if(ui_is_fp_allowed()) {
					  extern uint16_t match_id;
                      ui_handle_unlock_result(true, match_id);
                      g_need_open_door = 1; 
                  } else {
                      printf("Unlock Blocked: Admin mode.\r\n");
                  }
              }
              else if (fp_res == 2)
              {
                  if(ui_is_fp_allowed()) {
                      ui_handle_unlock_result(false,0);
                  }
              }
              else if (fp_res == 4 || fp_res == 5)
              {
                  if (fp_res == 4) 
                  {
                      extern uint16_t enroll_target_id; 
                      if (enroll_target_id != 0) {
                          printf("FreeRTOS: Enroll Normal FP success! ID: %d\r\n", enroll_target_id);
                          System_Report_Event("new_fp", "fp", enroll_target_id, "New Fingerprint Added");
					  } else {
                          printf("FreeRTOS: Admin FP (ID 0) Enrolled/Updated!\r\n");
                      }
                  }
                  enroll_wait_reset = 1;
                  enroll_finish_tick = HAL_GetTick();
              }
              
              // 动作完成，重置冷却时间
              if (fp_res >= 1 && fp_res <= 5)
              {
                  fp_cooldown_tick = HAL_GetTick();
                  fingerprint_touched_flag = 0; 
              }
          }
      }
		
     /* === 指纹触摸唤醒逻辑 === */
      if (fingerprint_touched_flag == 1)
      {
          fingerprint_touched_flag = 0; 
          printf("\r\n>>> EXTI Triggered! WAK pin detected touch.\r\n");
          
          bool was_screen_off = !is_screen_on; // 记录按下瞬间屏幕是否是黑的
          
          if (HAL_GetTick() - fp_cooldown_tick < 1500)
          {
              // 冷却期忽略
          }
          else if(g_door_state == 0)
          {
              printf("Action: Fingerprint touched, waking up module...\r\n");

              if (!is_screen_on) 
              {
                  GPIO_InitTypeDef GPIO_InitStruct = {0};
                  GPIO_InitStruct.Pin = GPIO_PIN_9;
                  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP; 
                  GPIO_InitStruct.Pull = GPIO_NOPULL;
                  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
                  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);
                  HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_SET); 
                  is_screen_on = true;
                  screen_wake_tick = HAL_GetTick(); // 记录亮屏时间戳
              }

              lv_disp_trig_activity(NULL); 
              
              if (!ui_is_system_locked()) 
              {
                  if (ui_is_fp_allowed()) {
                      // 1. WAK引脚已触发，指纹模块正在物理开机。
                      osDelay(300); 
                      
                      // 2. 清空底层 DMA，清理杂音
                      AS608_Restore_DMA();         
                      ulTaskNotifyTake(pdTRUE, 0); 
                      AS608_WakeUp();
                      osDelay(50);
                      
                      // 3. 发送获取图像的真实指令
                      AS608_Send_GetImage();
                      
                      fp_cooldown_tick = HAL_GetTick(); 
                      fp_is_waiting = 1;
                      fp_send_tick = HAL_GetTick();
                  } else {
                      printf("Ignore: Fingerprint disabled.\r\n");
                  }
              }
              else
              {
                  printf("Ignore: System is locked.\r\n");
                  
                  // === 核心修复：只有在系统锁定，且屏幕刚才亮着时，才播报 wait ===
                  if (!was_screen_off) {
                      g_voice_prompt = 3;
                  }
              }
          }
      }
    static uint32_t last_touch_tick = 0;
    if (HAL_GetTick() - last_touch_tick >= 20) 
    {
        last_touch_tick = HAL_GetTick();
        GTP_TouchProcess(); 
    }
    lv_timer_handler(); 
    
   if (g_voice_prompt > 0)
    {
        uint8_t prompt_type = g_voice_prompt;
        g_voice_prompt = 0; 
        
        if (audioTaskHandle != NULL) 
        {
            g_abort_playback = 1; 
            while(audioTaskHandle != NULL) osDelay(2); 
        }
        g_abort_playback = 0; 
        osThreadDef(AudioTask, AudioPlayTask, osPriorityNormal, 0, 1024);
        audioTaskHandle = osThreadCreate(osThread(AudioTask), (void *)((uint32_t)prompt_type));
    }
    
    uint32_t idle_time = lv_disp_get_inactive_time(NULL);

    if(is_screen_on && (idle_time > AUTO_OFF_TIME_MS))
    {
        GPIO_InitTypeDef GPIO_InitStruct = {0};
        GPIO_InitStruct.Pin = GPIO_PIN_9;
        GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP; 
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);
        
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_RESET);
        
        is_screen_on = false; 
        ui_enter_sleep_mode(); 
    }
	else if (!is_screen_on && (idle_time < 100)) 
    {
        GPIO_InitTypeDef GPIO_InitStruct = {0};
        GPIO_InitStruct.Pin = GPIO_PIN_9;
        GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP; 
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);
        
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_SET); 
        is_screen_on = true; 
		screen_wake_tick = HAL_GetTick(); // 记录亮屏时间戳
        osDelay(100); 
    }
    
    if (g_need_open_door == 1)
    {
        g_need_open_door = 0; 
        if (g_door_state == 0)
        {
            printf("Action: Unlocking door...\r\n");
            if (!is_screen_on) {
                HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_SET); 
                is_screen_on = true;
                lv_disp_trig_activity(NULL); 
            }
			ui_show_unlock_overlay();
            HAL_GPIO_WritePin(GPIOF, GPIO_PIN_7, GPIO_PIN_RESET);
            ui_show_unlock_success(); 
            Stepper_Rotate(90, 1); 
            g_door_state = 1;
            door_open_tick = HAL_GetTick(); 
        }
    }
    
    if (g_start_wifi_ap == 1)
    {
        g_start_wifi_ap = 0; 
        wifi_overlay = lv_obj_create(lv_scr_act());
        lv_obj_set_size(wifi_overlay, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(wifi_overlay, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(wifi_overlay, LV_OPA_90, 0); // 90%不透明度，防误触底部
        lv_obj_set_style_border_width(wifi_overlay, 0, 0);
        lv_obj_clear_flag(wifi_overlay, LV_OBJ_FLAG_SCROLLABLE); 
        
        // 文字提示
        lv_obj_t * label = lv_label_create(wifi_overlay);
        lv_label_set_text(label, LV_SYMBOL_WIFI " WiFi 配网模式\n\n请将手机连接至热点\n[ SmartLock_Config ]");
        lv_obj_set_style_text_color(label, lv_color_white(), 0); 
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(label, &my_font_chinese_28, 0);
        lv_obj_align(label, LV_ALIGN_CENTER, 0, -40);

        //底部红色的 EXIT 按钮
        lv_obj_t * exit_btn = lv_btn_create(wifi_overlay);
        lv_obj_set_size(exit_btn, 160, 60);
        lv_obj_align(exit_btn, LV_ALIGN_BOTTOM_MID, 0, -30);
        lv_obj_add_event_cb(exit_btn, ap_exit_btn_event_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_set_style_bg_color(exit_btn, lv_palette_main(LV_PALETTE_RED), 0);
        lv_obj_set_style_radius(exit_btn, 30, 0); 
        
        lv_obj_t * exit_label = lv_label_create(exit_btn);
        lv_label_set_text(exit_label, "退出");
        lv_obj_set_style_text_font(exit_label, &my_font_chinese_28, 0);
        lv_obj_center(exit_label);

        lv_refr_now(NULL); 
        g_trigger_ap_config = 1;
    }
    
    if (g_wifi_ap_done == 1)
    {
        g_wifi_ap_done = 0; 
        if (wifi_overlay != NULL) 
        {
            lv_obj_del(wifi_overlay);
            wifi_overlay = NULL;
        }
    }
    
    if (g_door_state == 1 && (HAL_GetTick() - door_open_tick >= 5000))
    {
        printf("Action: Auto locking door...\r\n");
        Stepper_Rotate(90, 0);
        g_door_state = 0;
        ui_hide_unlock_overlay();
        ui_reset_global();
        lv_disp_trig_activity(NULL); 
		g_voice_prompt = 4;
    }
		
    if (enroll_wait_reset == 1 && (HAL_GetTick() - enroll_finish_tick >= 2000))
    {
        enroll_wait_reset = 0;     
        ui_reset_global();         
        lv_disp_trig_activity(NULL); 
    }
    
    if (fp_is_waiting == 1 && (HAL_GetTick() - fp_send_tick > 1500))
    {
        fp_is_waiting = 0; 
        printf("\r\n[FATAL ERROR] AS608 Module NO RESPONSE!\r\n");
        printf(">>> The module is either DEAD or DISCONNECTED! <<<\r\n");
        printf(">>> Action needed: CHECK your TX(PA3) and RX(PA2) wires! <<<\r\n\r\n");
        
        AS608_Restore_DMA(); 
    }
	XH3650_Process();//处理刷卡模块的数据
	
	osDelay(5);
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

void Get_and_Print_RTC_Time(void)
{
    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};

    HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    extern volatile uint8_t fingerprint_touched_flag;
    if (GPIO_Pin == FINGER_TOUCH_Pin)
    {
        fingerprint_touched_flag = 1; 
    }
}

/* USER CODE END Application */
