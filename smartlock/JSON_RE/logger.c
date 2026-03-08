#include "logger.h"
#include "fatfs.h"
#include "rtc.h"
#include "wifi.h"
#include <stdio.h>
#include <string.h>
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"

extern RTC_HandleTypeDef hrtc;

volatile uint8_t g_has_pending_log = 0; 
char pending_json_buf[256];             
extern volatile uint8_t g_sd_lock;
// 引入网络状态标志位
extern volatile uint8_t g_wifi_connected;

// ==========================================================
// 1. 【双写机制】(智能防重复版：仅断网时才写入离线缓存)
// ==========================================================
void SD_Record_Log(const char* json_str) 
{
	if (strstr(json_str, "\"type\":\"del_fp\"")) {
        return; 
    }
    static FIL logFile; 
    
    // 1. 永远记录到主日志 log.txt (这是给 App 点击“读取SD卡”查岗用的)
    if (f_open(&logFile, "0:/log.txt", FA_OPEN_ALWAYS | FA_WRITE) == FR_OK) {
        f_lseek(&logFile, f_size(&logFile)); 
        f_puts(json_str, &logFile);
        f_puts("\n", &logFile); 
        f_close(&logFile);
        printf("SD Backup OK!\r\n"); 
    } else {
        printf("SD Backup FAILED!\r\n");
    }

    // 2. 断网时，才将数据放入影子文件！
    if (g_wifi_connected == 0) {
        if (f_open(&logFile, "0:/unsync.txt", FA_OPEN_ALWAYS | FA_WRITE) == FR_OK) {
            f_lseek(&logFile, f_size(&logFile)); 
            f_puts(json_str, &logFile);
            f_puts("\n", &logFile); 
            f_close(&logFile);
            printf("Saved to Offline Cache: unsync.txt\r\n");
        }
    }
}

// ==========================================================
// 2. 基础 JSON 上传引擎 (进阶版：增加断网实时感知拦截)
// ==========================================================
void WIFI_Upload_JSON(const char *json_str)
{
    
    static char pub_cmd[1050]; 
    static char send_len_cmd[32]; 
    uint8_t send_ok = 0; 
	uint8_t is_silent_sync = (strstr(json_str, "\"type\":\"new_fp\"") != NULL) || 
                             (strstr(json_str, "\"type\":\"del_fp\"") != NULL);

    // ----------------------------------------
    // 动作 1：发送给巴法云 (兼具网络连通性探测功能)
    // ----------------------------------------
    if (!is_silent_sync) 
    {
        sprintf(pub_cmd, "cmd=2&uid=%s&topic=%s&msg=%s\r\n", BEMFA_UID, BEMFA_TOPIC, json_str);
        sprintf(send_len_cmd, "AT+CIPSEND=0,%d\r\n", strlen(pub_cmd)); 
        
        if (WIFI_Send_AT_Cmd(send_len_cmd, ">", 2000)) {
            if (WIFI_Send_AT_Cmd(pub_cmd, "cmd=2", 3000)) {
                send_ok = 1; 
            }
        }

        if (send_ok == 0) {
            g_wifi_connected = 0;
            printf("Network Drop Detected in Upload!\r\n");
            return; // 巴法云断开，直接退出
        } else {
            g_wifi_connected = 1;
        }
    }
    else 
    {
        // 如果是静默同步，我们跳过了巴法云，但为了防止断网硬发导致卡死，
        // 我们依然要检查一下当前的全局网络标志位
        if (g_wifi_connected == 0) {
            return; 
        }
    }
    // ----------------------------------------
    // 动作 2：直接发送给阿里云 (通道 1) - 永久存库！
    // ----------------------------------------
    if (strstr(json_str, "\"type\":\"unlock\"")|| 
        strstr(json_str, "\"type\":\"alarm\"") || 
        strstr(json_str, "\"type\":\"del_fp\"")||
		strstr(json_str, "\"type\":\"new_fp\""))
    {
        printf(">>> Double-Sending to Aliyun Cloud... <<<\r\n");
        
        if (WIFI_Send_AT_Cmd("AT+CIPSTART=1,\"TCP\",\"fc-mp-2df02d35-ef45-4e53-bca9-adf90a18e998.next.bspapp.com\",80\r\n", "CONNECT", 4000))
        {
            static char http_req[512];
            static char http_body[256];
            
            sprintf(http_body, "{\"topic\":\"%s\",\"msg\":%s}", BEMFA_TOPIC, json_str);
            
            sprintf(http_req, 
                    "POST /bemfa_webhook HTTP/1.1\r\n"
                    "Host: fc-mp-2df02d35-ef45-4e53-bca9-adf90a18e998.next.bspapp.com\r\n"
                    "Content-Type: application/json\r\n"
                    "Content-Length: %d\r\n"
                    "Connection: close\r\n\r\n"
                    "%s", 
                    strlen(http_body), http_body);
            
            sprintf(send_len_cmd, "AT+CIPSEND=1,%d\r\n", strlen(http_req)); 
            
            if (WIFI_Send_AT_Cmd(send_len_cmd, ">", 2000)) {
                WIFI_Send_AT_Cmd(http_req, "SEND OK", 3000); 
            }
            
            // 致命的冷启动丢包修复
            // 必须让 ESP8266 保持连接 1.5 秒，给阿里云云函数足够的时间唤醒并执行数据库写入操作。
            // 否则过早发送 CIPCLOSE 会直接导致云端判定“请求被强行中止”而撤销写库操作！
            osDelay(1500); 

            extern UART_HandleTypeDef huart3;
            HAL_UART_Transmit(&huart3, (uint8_t*)"AT+CIPCLOSE=1\r\n", 15, 100);
            osDelay(50); 
            printf(">>> Aliyun Double-Send Finished! <<<\r\n");
        }
    }
}

// ==========================================================
// 3. 实时产生日志的发送
// ==========================================================
void Execute_Pending_Log(void)
{
    if(g_has_pending_log == 1) {
        // 先尝试发网。如果失败，里面会把 g_wifi_connected 置 0
        WIFI_Upload_JSON(pending_json_buf); 

        while(1) {
            taskENTER_CRITICAL(); 
            if(g_sd_lock == 0) { g_sd_lock = 1; taskEXIT_CRITICAL(); break; }
            taskEXIT_CRITICAL();
            osDelay(10); 
        }
        // SD 卡写入函数会自行判断当前最新的 g_wifi_connected 状态
        SD_Record_Log(pending_json_buf);    
        g_sd_lock = 0;         
        g_has_pending_log = 0; 
    }
}

void System_Report_Event(const char* type, const char* method, uint16_t id, const char* extra_msg)
{
    if(g_has_pending_log == 1) return; 

    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};
    
    HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);
    uint16_t ms = HAL_GetTick() % 1000;

    sprintf(pending_json_buf, "{\"type\":\"%s\",\"method\":\"%s\",\"id\":%d,\"msg\":\"%s\",\"time\":\"20%02d-%02d-%02d %02d:%02d:%02d.%03d\"}",
            type, method, id, extra_msg, 
            sDate.Year, sDate.Month, sDate.Date, sTime.Hours, sTime.Minutes, sTime.Seconds, ms);
            
    g_has_pending_log = 1; 
}

// ==========================================================
// 4. 【断网重传】缓存文件同步到云
// ==========================================================
void Sync_Offline_Logs(void)
{
    static uint32_t read_offset = 0; 
    uint32_t prev_offset = read_offset; 
    
    static char line_buf[256];
    static FIL tempFile;
    int read_success = 0;

    taskENTER_CRITICAL();
    if(g_sd_lock == 0) { g_sd_lock = 1; taskEXIT_CRITICAL(); }
    else { taskEXIT_CRITICAL(); return; } 
    
    if (f_open(&tempFile, "0:/sending.txt", FA_READ) == FR_OK) {
        f_close(&tempFile); 
    } else {
        if (f_rename("0:/unsync.txt", "0:/sending.txt") == FR_OK) {
            read_offset = 0; 
            prev_offset = 0;
        }
    }
    g_sd_lock = 0; 

    taskENTER_CRITICAL();
    if(g_sd_lock == 0) { g_sd_lock = 1; taskEXIT_CRITICAL(); }
    else { taskEXIT_CRITICAL(); return; }
    
    if (f_open(&tempFile, "0:/sending.txt", FA_READ) == FR_OK) {
        f_lseek(&tempFile, read_offset); 
        if (f_gets(line_buf, sizeof(line_buf), &tempFile) != NULL) {
            read_offset = f_tell(&tempFile); 
            read_success = 1;
        }
        f_close(&tempFile);
    }
    g_sd_lock = 0; 

    if (read_success) {
        line_buf[strcspn(line_buf, "\r\n")] = 0; 
        if (strlen(line_buf) > 10) {
            printf(">>> Syncing Offline Log...\r\n");
            WIFI_Upload_JSON(line_buf); 
            
            if (g_wifi_connected == 0) {
                read_offset = prev_offset; 
                printf(">>> Sync failed due to network. Rollback offset. <<<\r\n");
            }
        }
    } else {
        taskENTER_CRITICAL();
        if(g_sd_lock == 0) { 
            g_sd_lock = 1; taskEXIT_CRITICAL(); 
            if(f_unlink("0:/sending.txt") == FR_OK) read_offset = 0;
            g_sd_lock = 0; 
        } else { taskEXIT_CRITICAL(); }
    }
}
// ==========================================================
// 读取 SD 卡末尾2条日志并通过 TCP 上传
// ==========================================================
void SD_Read_Log_And_Upload(void) 
{
    if (g_wifi_connected == 0) return;

    static FIL logFile;
    // 加大读取容量，确保能完整包容最后2条长报警日志
    static char raw_buf[450];       
    static char escape_buf[200];   
    static char at_cmd[450];              
    char send_len_cmd[32]; 
    UINT br;
    
    // 1. 获取全局 SD 卡锁
    while(1) {
        taskENTER_CRITICAL();
        if(g_sd_lock == 0) { g_sd_lock = 1; taskEXIT_CRITICAL(); break; }
        taskEXIT_CRITICAL();
        osDelay(10);
    }
    
    // 2. 读取末尾 400 字节
    if (f_open(&logFile, "0:/log.txt", FA_READ) == FR_OK) {
        uint32_t size = f_size(&logFile);
        uint32_t read_len = (size > 400) ? 400 : size; 
        f_lseek(&logFile, size - read_len);
        f_read(&logFile, raw_buf, read_len, &br);
        raw_buf[br] = '\0';
        f_close(&logFile);
    } else {
        strcpy(raw_buf, "{\"error\":\"SD Card Log is empty or error\"}");
    }
    g_sd_lock = 0; 
    
    // 3. 倒序寻找最后两个 '{' (定位最后两条日志的起点)
    char *p1 = NULL; // 倒数第二条
    char *p2 = NULL; // 最后一条
    int len = strlen(raw_buf);
    int brace_count = 0;
    
    for (int i = len - 1; i >= 0; i--) {
        if (raw_buf[i] == '{') {
            brace_count++;
            if (brace_count == 1) {
                p2 = &raw_buf[i];
            } else if (brace_count == 2) {
                p1 = &raw_buf[i];
                break; // 找到两条就停止
            }
        }
    }
    
    // 4.遍历提取并拼接两条日志
    char *logs_to_parse[2] = {p1, p2};
    int escape_idx = 0;
    memset(escape_buf, 0, sizeof(escape_buf));

    for(int i = 0; i < 2; i++) {
        char *valid_start = logs_to_parse[i];
        if (valid_start == NULL) continue; // 防呆：如果只有一条记录，p1 为 NULL，自动跳过
        
        char type_str[16] = {0};
        char method_str[16] = {0};
        char id_str[16] = {0};
        char time_str[32] = {0};
        char *p;
        
        // ① 提取 type 
        if ((p = strstr(valid_start, "\"type\":\"")) != NULL) {
            p += 8; int k = 0; while(*p != '"' && *p != '\0' && k < 15) type_str[k++] = *p++;
        }
        // ② 提取 method
        if ((p = strstr(valid_start, "\"method\":\"")) != NULL) {
            p += 10; int k = 0; while(*p != '"' && *p != '\0' && k < 15) method_str[k++] = *p++;
        }
        // ③ 提取 id 
        if ((p = strstr(valid_start, "\"id\":")) != NULL) {
            p += 5; int k = 0; while(*p != ',' && *p != '}' && *p != '\0' && k < 15) id_str[k++] = *p++;
        }
        // ④ 提取 time 
        if ((p = strstr(valid_start, "\"time\":\"")) != NULL) {
            p += 8; int k = 0; while(*p != '.' && *p != '"' && *p != '\0' && k < 31) time_str[k++] = *p++; 
        }

        // 如果已经存入了一条，就在中间加一个明显的分隔符
        if (escape_idx > 0) {
            strcpy(&escape_buf[escape_idx], "  ||  ");
            escape_idx += 6;
        }
        
        // 拼接到总字符串中
        sprintf(&escape_buf[escape_idx], "[%s] %s ID:%s %s", type_str, method_str, id_str, time_str);
        escape_idx = strlen(escape_buf);
    }

    if(escape_idx == 0) {
        strcpy(escape_buf, "No logs found");
    }
    
    // 5. 拼装 TCP 指令 (总体积在 180 字节左右，极其安全)
    sprintf(at_cmd, "cmd=2&uid=%s&topic=%s&msg={\"type\":\"sd_log\",\"t\":%u,\"content\":\"%s\"}\r\n", 
            BEMFA_UID, BEMFA_TOPIC, (unsigned int)(HAL_GetTick() % 100000), escape_buf);
            
    sprintf(send_len_cmd, "AT+CIPSEND=0,%d\r\n", strlen(at_cmd));

    printf("--- Final Payload Preview ---\r\n%s-----------------------------\r\n", at_cmd);

    // 强行等待 1.5 秒避开 1 秒 1 次的限流
    osDelay(1500); 

    // 6. 发送给单片机 WIFI 模块
    if (WIFI_Send_AT_Cmd(send_len_cmd, ">", 2000)) {
        WIFI_Send_AT_Cmd(at_cmd, "cmd=2", 3000);
    }
    
    printf("SD Log Uploaded via TCP (Len: %d bytes)\r\n", strlen(at_cmd));
}
