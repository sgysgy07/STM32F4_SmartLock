#include "XH3650.h"
#include "cmsis_os.h"
#include <string.h>
#include <stdio.h>
#include "ui_lock.h"
#include "logger.h"
#include "eeprom.h"
#include "buzzer.h"

uint8_t rfid_rx_byte;
uint8_t rfid_rx_buf[64];
uint8_t rfid_rx_len = 0;

extern UART_HandleTypeDef huart1;

// 状态机：0=正常开门, 1=覆盖卡1, 2=覆盖卡2, 3=覆盖卡3, 4=识别测试
volatile uint8_t g_rfid_work_mode = 0; 

extern volatile uint8_t g_voice_prompt;

extern volatile uint8_t g_door_state;

void XH3650_Process(void)
{
    if (rfid_rx_len >= 12) 
    {
        osDelay(50); // 等待串口数据接收完整
        
        if (rfid_rx_buf[0] == 0x04) 
        {
            uint8_t read_uid[4];
            memcpy(read_uid, &rfid_rx_buf[7], 4);
            printf("\r\n>>> RFID Scanned! ID: %02X %02X %02X %02X <<<\r\n", 
                    read_uid[0], read_uid[1], read_uid[2], read_uid[3]);

            // ==========================================
            // 分支 A: 覆盖录入模式 (状态 1, 2, 3)
            // ==========================================
            if (g_rfid_work_mode >= 1 && g_rfid_work_mode <= 3) 
            {
                uint8_t slot = g_rfid_work_mode - 1; // 转换为下标 0, 1, 2
                EEPROM_Write_RFID_Card_Slot(slot, read_uid);
                ui_rfid_feedback(g_rfid_work_mode, slot); // 通知屏幕显示成功并播报语音
                g_rfid_work_mode = 0; // 录完立刻退出录入模式，防止重复误刷
            }
            // ==========================================
            // 分支 B: 识别验证模式 (状态 4)
            // ==========================================
            else if (g_rfid_work_mode == 4) 
            {
                int8_t slot = EEPROM_Check_RFID_Card(read_uid);
                ui_rfid_feedback(4, slot); // 通知屏幕显示识别结果
                g_rfid_work_mode = 0;      // 识别完退出
            }
            // ==========================================
            // 分支 C: 正常开门模式 (状态 0)
            // ==========================================
            else 
            {
                if (g_door_state == 1) 
                {
                    printf("Door is already open, ignoring RFID...\r\n");
                }
                // 【新增核心拦截】：如果当前在管理员菜单，直接拒绝开锁！
                else if (!ui_is_unlock_allowed()) 
                {
                    printf("RFID Unlock Denied! Currently in Admin Menu.\r\n");
                    Buzzer_Beep_IT(50); // 短鸣提示用户当前禁止开锁
                }
                // 检查系统是否已被锁定 (密码/指纹/刷卡连续错误多次)
                else if (ui_is_system_locked() || g_safe_mode) 
                {
                    g_voice_prompt = 3; // 语音播报“系统已锁定”
                }
                else 
                {
                    // 去 EEPROM 查验是否存在这张卡
                    int8_t slot = EEPROM_Check_RFID_Card(read_uid);
                    if (slot >= 0) 
                    {
                        ui_handle_card_unlock_result(true, slot + 1); 
                    }
                    else 
                    {
                        ui_handle_card_unlock_result(false, 0); 
                    }
                }
            }
        }
        
        // 处理完一次完整数据后清空缓冲区
        memset(rfid_rx_buf, 0, sizeof(rfid_rx_buf));
        rfid_rx_len = 0;
    }
}

void XH3650_UART_RxCallback(void) {
    rfid_rx_buf[rfid_rx_len++] = rfid_rx_byte;
    if (rfid_rx_len >= 64) rfid_rx_len = 0; 
    HAL_UART_Receive_IT(&huart1, &rfid_rx_byte, 1);
}
