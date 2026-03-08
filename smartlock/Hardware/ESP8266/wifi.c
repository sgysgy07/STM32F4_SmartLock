#include "wifi.h"
#include "usart.h" 
#include "cmsis_os.h"
#include <string.h>
#include <stdio.h>
#include "rtc.h"
#include "eeprom.h"
#include "logger.h"
#include "as608.h"
#include <stdlib.h> // 需要用到atoi
#include "fatfs.h"
#include "ui_lock.h"
#include "XH3650.h" // 引入刷卡模块头文件

extern UART_HandleTypeDef huart3; 
extern RTC_HandleTypeDef hrtc;
extern volatile uint8_t g_need_open_door; // 引入开门标志位
extern volatile uint8_t g_voice_prompt;
extern char g_admin_password[];

// 引入获取天数的函数
extern uint32_t Get_Current_Days(void);
extern uint32_t Get_Unix_Time(void); // 引入时间戳函数

#define WIFI_RX_BUF_SIZE 256
uint8_t wifi_rx_buf[WIFI_RX_BUF_SIZE];
uint16_t wifi_rx_len = 0;
uint8_t rx_data; 

extern void SD_Read_Log_And_Upload(void);
extern void AS608_Query_And_Upload_FP_List(void);

/**
 * @brief  初始化 WIFI 串口接收中断
 */
void WIFI_Init(void)
{
    __HAL_UART_CLEAR_OREFLAG(&huart3);
    memset(wifi_rx_buf, 0, sizeof(wifi_rx_buf));
    wifi_rx_len = 0;
    HAL_UART_Receive_IT(&huart3, &rx_data, 1);
}

//  WiFi 专属接收处理函数
void WIFI_UART_RxCallback(void)
{
    if (wifi_rx_len < 255) 
    {
        wifi_rx_buf[wifi_rx_len++] = rx_data;
        wifi_rx_buf[wifi_rx_len] = '\0'; 
    }
    HAL_UART_Receive_IT(&huart3, &rx_data, 1);
}

/**
 * @brief  向 ESP8266 发送 AT 指令并等待应答(错误快速处理控制)
 */
uint8_t WIFI_Send_AT_Cmd(char *cmd, char *ack, uint32_t timeout)
{
    memset(wifi_rx_buf, 0, sizeof(wifi_rx_buf));
    wifi_rx_len = 0;
    
    HAL_UART_Transmit(&huart3, (uint8_t *)cmd, strlen(cmd), 100);
    printf("-> Sent AT CMD (len=%d)\r\n", strlen(cmd));
    
    uint32_t start_time = HAL_GetTick();
    while((HAL_GetTick() - start_time) < timeout)
    {
        if (strstr((char*)wifi_rx_buf, ack) != NULL) 
        {
            return 1; 
        }
        
        if (strstr((char*)wifi_rx_buf, "ERROR") != NULL || strstr((char*)wifi_rx_buf, "FAIL") != NULL) 
        {
            printf("<- Intercepted Error! ESP8266 Said: [%s]\r\n", wifi_rx_buf);
            return 0; 
        }
        
        osDelay(10); 
    }
    
    printf("<- Error: Timeout! ESP8266 Said: [%s]\r\n", wifi_rx_buf);
    return 0; 
}

/**
 * @brief  解析 ESP8266 返回的 NTP 字符串并更新 RTC
 */
void WIFI_Parse_NTP_And_Set_RTC(char *str)
{
    char week[5], month_str[5];
    int day, hour, min, sec, year;
    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};

    if (sscanf(str, "%*[^:]:%s %s %d %d:%d:%d %d", week, month_str, &day, &hour, &min, &sec, &year) == 7)
    {
        sTime.Hours = (uint8_t)hour;
        sTime.Minutes = (uint8_t)min;
        sTime.Seconds = (uint8_t)sec;
        sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
        sTime.StoreOperation = RTC_STOREOPERATION_RESET;
        HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN);

        const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        for (int i = 0; i < 12; i++) {
            if (strcmp(month_str, months[i]) == 0) {
                sDate.Month = i + 1;
                break;
            }
        }

        sDate.Date = (uint8_t)day;
        sDate.Year = (uint8_t)(year - 2000); 
        HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN);

        HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, 0x5052);
        printf(">>> [SUCCESS] RTC Updated to: 20%02d-%02d-%02d %02d:%02d:%02d <<<\r\n", sDate.Year, sDate.Month, sDate.Date, sTime.Hours, sTime.Minutes, sTime.Seconds);
    }
}

/*
 * @brief  连接 WiFi 并同步网络时间
 */
uint8_t WIFI_Sync_Time_From_Net(void)
{
    printf("\r\n--- Starting Network Time Sync ---\r\n");

    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char pwd[WIFI_PWD_MAX_LEN] = {0};
    EEPROM_Read_WIFI(ssid, pwd);

    if(strlen(ssid) == 0) {
        printf("No WiFi config found! Please setup via Admin Menu.\r\n");
        return 0; 
    }

    if (!WIFI_Send_AT_Cmd("AT+CWMODE=1\r\n", "OK", 1000)) return 0;

    char cmd[150];
    sprintf(cmd, "AT+CWJAP=\"%s\",\"%s\"\r\n", ssid, pwd);
    printf("Connecting to %s...\r\n", ssid);
    
    if (!WIFI_Send_AT_Cmd(cmd, "OK", 15000)) {
        printf("WiFi Connect Failed!\r\n");
        return 0;
    }

    if (!WIFI_Send_AT_Cmd("AT+CIPSNTPCFG=1,8,\"ntp1.aliyun.com\",\"ntp2.aliyun.com\"\r\n", "OK", 2000)) return 0;

    osDelay(2000); 

    for (int i = 0; i < 3; i++) {
        __HAL_UART_CLEAR_OREFLAG(&huart3);
        if (WIFI_Send_AT_Cmd("AT+CIPSNTPTIME?\r\n", "+CIPSNTPTIME:", 2000)) {
            if (strstr((char*)wifi_rx_buf, "1970") != NULL) {
                osDelay(2000);
                continue;
            }
            WIFI_Parse_NTP_And_Set_RTC((char *)wifi_rx_buf);
            return 1;
        }
        osDelay(1000);
    }
    return 0;
}

/**
 * @brief  开启 WiFi 热点模式配置并等待手机发来数据
 */
void WIFI_Start_AP_Config(void)
{
    extern volatile uint8_t g_exit_wifi_ap;
    
    printf("Cleaning up existing connections...\r\n");
    WIFI_Send_AT_Cmd("AT+CIPCLOSE\r\n", "OK", 1000); 
    osDelay(200);
    WIFI_Send_AT_Cmd("AT+CWQAP\r\n", "OK", 1000);    
    osDelay(500);                                    
    
    WIFI_Send_AT_Cmd("AT\r\n", "OK", 1000);
    WIFI_Send_AT_Cmd("AT+CWMODE=3\r\n", "OK", 1000); 
    WIFI_Send_AT_Cmd("AT+CWSAP=\"SmartLock_Config\",\"\",1,0\r\n", "OK", 3000); 
    
    WIFI_Send_AT_Cmd("AT+CIPMUX=1\r\n", "OK", 1000); 
    WIFI_Send_AT_Cmd("AT+CIPSERVER=1,8080\r\n", "OK", 1000); 
    
    printf("AP Started! Waiting for phone (IP 192.168.4.1 Port 8080)...\r\n");
   
    while(1) 
    {
        if (g_exit_wifi_ap == 1) {
            printf("\r\n>>> AP Config Cancelled by User (EXIT) <<<\r\n");
            g_exit_wifi_ap = 0; 
            WIFI_Send_AT_Cmd("AT+CIPSERVER=0\r\n", "OK", 1000);
            WIFI_Send_AT_Cmd("AT+CWMODE=1\r\n", "OK", 1000);
            break; 
        }

        if (wifi_rx_len > 0) 
        {
            char *wifi_cmd_ptr = strstr((char*)wifi_rx_buf, "WIFI:");
            if (wifi_cmd_ptr != NULL) 
            {
                char new_ssid[WIFI_SSID_MAX_LEN] = {0};
                char new_pwd[WIFI_PWD_MAX_LEN] = {0};
                
                wifi_cmd_ptr += 5; // 跳过 "WIFI:"
                char *comma_ptr = strchr(wifi_cmd_ptr, ',');
                if (comma_ptr != NULL) {
                    // 提取账号
                    int ssid_len = comma_ptr - wifi_cmd_ptr;
                    if (ssid_len >= WIFI_SSID_MAX_LEN) ssid_len = WIFI_SSID_MAX_LEN - 1;
                    strncpy(new_ssid, wifi_cmd_ptr, ssid_len);
                    
                    // 提取密码 (去掉末尾的 \r 或 \n)
                    char *pwd_start = comma_ptr + 1;
                    int pwd_len = 0;
                    while(pwd_start[pwd_len] != '\0' && pwd_start[pwd_len] != '\r' && pwd_start[pwd_len] != '\n') {
                        pwd_len++;
                    }
                    if (pwd_len >= WIFI_PWD_MAX_LEN) pwd_len = WIFI_PWD_MAX_LEN - 1;
                    strncpy(new_pwd, pwd_start, pwd_len);

                    printf("\r\n>>> AP Got Target WiFi via TCP: [%s] [%s] <<<\r\n", new_ssid, new_pwd);
                    EEPROM_Save_WIFI(new_ssid, new_pwd); 

                    // 回复 TCP 助手 OK
                    char http_resp[] = "OK\r\n";
                    char send_len_cmd[32];
                    sprintf(send_len_cmd, "AT+CIPSEND=0,%d\r\n", strlen(http_resp));
                    if (WIFI_Send_AT_Cmd(send_len_cmd, ">", 1000)) {
                        HAL_UART_Transmit(&huart3, (uint8_t*)http_resp, strlen(http_resp), 500);
                    }
                    osDelay(500);

                    WIFI_Send_AT_Cmd("AT+CIPSERVER=0\r\n", "OK", 1000);
                    WIFI_Send_AT_Cmd("AT+CWMODE=1\r\n", "OK", 1000);
                    break; 
                }
            }
            // 从 wifi_rx_buf 中寻找
            char *ssid_ptr = strstr((char*)wifi_rx_buf, "ssid=");
            char *pwd_ptr = strstr((char*)wifi_rx_buf, "pwd=");

            if (ssid_ptr != NULL && pwd_ptr != NULL) 
            {
                // 1. 强制使用宏定义分配内存
                char new_ssid[WIFI_SSID_MAX_LEN] = {0};
                char new_pwd[WIFI_PWD_MAX_LEN] = {0};
                
                ssid_ptr += 5; // 跳过 "ssid="
                pwd_ptr += 4;  // 跳过 "pwd="

                // 2. 提取 ssid，严格限制拷贝长度不超过 31
                char *amp = strchr(ssid_ptr, '&');
                if (amp != NULL) {
                    int len = amp - ssid_ptr;
                    if (len >= WIFI_SSID_MAX_LEN) len = WIFI_SSID_MAX_LEN - 1; // 防止溢出
                    strncpy(new_ssid, ssid_ptr, len);
                }

                // 3. 提取 pwd，严格限制拷贝长度不超过 31
                char *http_ptr = strstr(pwd_ptr, " HTTP");
                if (http_ptr != NULL) {
                    int len = http_ptr - pwd_ptr;
                    if (len >= WIFI_PWD_MAX_LEN) len = WIFI_PWD_MAX_LEN - 1; // 防止溢出
                    strncpy(new_pwd, pwd_ptr, len);
                } else {
                    // 最多只拷 31 个字节
                    strncpy(new_pwd, pwd_ptr, WIFI_PWD_MAX_LEN - 1); 
                }

                printf("\r\n>>> AP Got Target WiFi: [%s] [%s] <<<\r\n", new_ssid, new_pwd);
                EEPROM_Save_WIFI(new_ssid, new_pwd); 

                char http_resp[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
                char send_len_cmd[32];
                sprintf(send_len_cmd, "AT+CIPSEND=0,%d\r\n", strlen(http_resp));
                
                if (WIFI_Send_AT_Cmd(send_len_cmd, ">", 1000)) {
                    HAL_UART_Transmit(&huart3, (uint8_t*)http_resp, strlen(http_resp), 500);
                }
                osDelay(500);

                WIFI_Send_AT_Cmd("AT+CIPSERVER=0\r\n", "OK", 1000);
                WIFI_Send_AT_Cmd("AT+CWMODE=1\r\n", "OK", 1000);
                break; 
            }
            
            if (wifi_rx_len > 15) {
                memset(wifi_rx_buf, 0, sizeof(wifi_rx_buf));
                wifi_rx_len = 0;
            }
        }
        osDelay(100); 
    }
}

/**
 * @brief  连接巴法云 TCP 服务器(稳定性重试双保险版)
 */
uint8_t WIFI_Connect_Bemfa(void)
{
    printf("\r\n--- Connecting to Bemfa Cloud ---\r\n");
    
    WIFI_Send_AT_Cmd("AT+CIPMUX=1\r\n", "OK", 1000);
    osDelay(3000); 

    uint8_t tcp_connected = 0;
    
    for (int i = 1; i <= 2; i++) 
    {
        WIFI_Send_AT_Cmd("AT+CIPCLOSE=0\r\n", "OK", 500);
        osDelay(500); 
        
        printf(">>> Try %d: Connecting TCP to Bemfa (Port: 8344)...\r\n", i);
        
        if (WIFI_Send_AT_Cmd("AT+CIPSTART=0,\"TCP\",\"bemfa.com\",8344\r\n", "CONNECT", 10000)) {
            tcp_connected = 1;
            break;
        } 
        else if (WIFI_Send_AT_Cmd("AT+CIPSTART=0,\"TCP\",\"119.91.109.180\",8344\r\n", "CONNECT", 10000)) {
            tcp_connected = 1;
            break;
        }
        osDelay(1000); 
    }

    if (!tcp_connected) {
        printf("Bemfa TCP Connect Completely Failed!\r\n");
        return 0;
    }
    
    char sub_cmd[128];
    sprintf(sub_cmd, "cmd=1&uid=%s&topic=%s\r\n", BEMFA_UID, BEMFA_TOPIC);
    
    char send_len_cmd[32];
    sprintf(send_len_cmd, "AT+CIPSEND=0,%d\r\n", strlen(sub_cmd));
    
    if (WIFI_Send_AT_Cmd(send_len_cmd, ">", 2000)) {
        if (WIFI_Send_AT_Cmd(sub_cmd, "cmd=1", 3000)) {
            printf(">>> Bemfa Subscribed Successfully! <<<\r\n");
            return 1;
        }
    }
    return 0;
}
// =========================================================================
// 【新增】提取 JSON 中的整数值（完美兼容带空格、带引号的各种不规则格式）
// =========================================================================
int extract_json_int(const char* json_str, const char* key) {
    char search_key[32];
    sprintf(search_key, "\"%s\"", key);
    char *p = strstr(json_str, search_key);
    if (p) {
        p += strlen(search_key); // 跳过 "key"
        // 跳过后面的冒号、空格、引号等无用符号
        while (*p != '\0' && (*p == ':' || *p == ' ' || *p == '\"')) {
            p++;
        }
        return atoi(p); // 提取真正的数字
    }
    return 0;
}

/**
 * @brief  检测巴法云下发的远程指令(处理手机App或小程序发过来的消息)
 */
void WIFI_Check_Bemfa_Cmd(void)
{
    if (wifi_rx_len > 0) 
    {
        char *json_start = strchr((char*)wifi_rx_buf, '{'); 

       if (strstr((char*)wifi_rx_buf, "msg=on") != NULL || 
            (json_start && strstr(json_start, "\"cmd\":\"open\""))) 
        {
            
            if (!ui_is_unlock_allowed()) {
                printf(">>> Remote Unlock Denied! Currently in Admin Menu. <<<\r\n");
            } 
            else if (ui_is_system_locked()) {
                printf(">>> Remote Unlock Denied! System Locked. <<<\r\n");
            } else {
                printf(">>> Remote Unlock! <<<\r\n");
                System_Report_Event("unlock", "app", 0, "Remote Unlock");
                g_need_open_door = 1; 
                g_voice_prompt = 1;
            }
        }
        else if (json_start != NULL) 
        {
            if (strstr(json_start, "\"cmd\":\"del_fp\"")) {
                char *id_ptr = strstr(json_start, "\"id\":");
                if (id_ptr) {
                    int del_id = atoi(id_ptr + 5); 
                    printf(">>> App CMD: Delete FP ID %d <<<\r\n", del_id);
                    AS608_Send_DeleteChar(del_id, 1);
                    System_Report_Event("del_fp", "app", del_id, "App Deleted FP");
                }
            }
            else if (strstr(json_start, "\"cmd\":\"query_fp_list\"")) {
                printf(">>> App CMD: Query FP List <<<\r\n");
                AS608_Query_And_Upload_FP_List(); 
            }
            else if (strstr(json_start, "\"cmd\":\"clear_sd\"")) {
                char *pwd_ptr = strstr(json_start, "\"pwd\":\"");
                if (pwd_ptr) {
                    char req_pwd[10] = {0};
                    sscanf(pwd_ptr + 7, "%[^\"]", req_pwd); 
                    if (strcmp(req_pwd, g_admin_password) == 0) {
                        f_unlink("0:/log.txt"); 
                        System_Report_Event("alarm", "app", 0, "Admin Cleared SD Logs");
                    } else {
                        WIFI_Upload_JSON("{\"type\":\"error\",\"msg\":\"Admin PWD Error\"}");
                    }
                }
            }
            else if (strstr(json_start, "\"cmd\":\"wifi_config\"")) {
                char *s_ptr = strstr(json_start, "\"ssid\":\"");
                char *p_ptr = strstr(json_start, "\"pwd\":\"");
                if (s_ptr && p_ptr) {
                    char new_ssid[WIFI_SSID_MAX_LEN] = {0}; 
                    char new_pwd[WIFI_PWD_MAX_LEN] = {0};
                    sscanf(s_ptr + 8, "%31[^\"]", new_ssid); 
                    sscanf(p_ptr + 7, "%31[^\"]", new_pwd);
                    EEPROM_Save_WIFI(new_ssid, new_pwd);
                    System_Report_Event("alarm", "app", 0, "WiFi Changed, Rebooting...");
                    osDelay(1000);
                    NVIC_SystemReset(); 
                }
            }
            else if (strstr(json_start, "\"cmd\":\"read_sd_log\"")) {
                printf(">>> App CMD: Read SD Log <<<\r\n");
                SD_Read_Log_And_Upload();					
            }
            else if (strstr(json_start, "\"cmd\":\"safe_mode_on\"")) {
                extern volatile uint8_t g_safe_mode;
                g_safe_mode = 1;
                EEPROM_Save_Safe_Mode(1); 
                ui_reset_global();        
                osDelay(200); 
                char reply[128];
                sprintf(reply, "{\"type\":\"safe_mode_status\",\"t\":%u,\"state\":\"on\"}", (unsigned int)(HAL_GetTick() % 100000));
                WIFI_Upload_JSON(reply);
            }
            else if (strstr(json_start, "\"cmd\":\"safe_mode_off\"")) {
                extern volatile uint8_t g_safe_mode;
                g_safe_mode = 0;
                EEPROM_Save_Safe_Mode(0); 
                ui_reset_global();        
                osDelay(200); 
                char reply[128];
                sprintf(reply, "{\"type\":\"safe_mode_status\",\"t\":%u,\"state\":\"off\"}", (unsigned int)(HAL_GetTick() % 100000));
                WIFI_Upload_JSON(reply);
            }
            else if (strstr(json_start, "\"cmd\":\"query_safe_mode\"")) {
                extern volatile uint8_t g_safe_mode;
                osDelay(200); 
                char reply[128];
                if (g_safe_mode) {
                    sprintf(reply, "{\"type\":\"safe_mode_status\",\"t\":%u,\"state\":\"on\"}", (unsigned int)(HAL_GetTick() % 100000));
                } else {
                    sprintf(reply, "{\"type\":\"safe_mode_status\",\"t\":%u,\"state\":\"off\"}", (unsigned int)(HAL_GetTick() % 100000));
                }
                WIFI_Upload_JSON(reply);
            }
            // ============================================
            // 下发临时密码 (超强鲁棒解析版)
            // ============================================
            else if (strstr(json_start, "\"cmd\":\"add_temp_pwd\"")) 
            {
                char pwd[10] = {0};
                
                char *pwd_ptr = strstr(json_start, "\"pwd\":\"");
                if (pwd_ptr) sscanf(pwd_ptr + 7, "%6[^\"]", pwd);
                
                // 提取函数，无视 JSON 中的任何空格
                int days = extract_json_int(json_start, "days");
                int hours = extract_json_int(json_start, "hours");

                // 解析失败（或App发了0天0小时），强制保底1小时，防止当场暴毙
                if (days == 0 && hours == 0) {
                    hours = 1;
                }

                int slot = -1;
                for(int i = 0; i < MAX_TEMP_PWDS; i++) {
                    if(g_temp_pwds[i].valid != 1) { 
                        slot = i; 
                        break; 
                    }
                }
                
                if (slot >= 0) {
                    g_temp_pwds[slot].valid = 1;
                    strncpy(g_temp_pwds[slot].pwd, pwd, 6);
                    g_temp_pwds[slot].pwd[6] = '\0';
                    
                    // 计算并存储精确到秒的绝对时间戳
                    g_temp_pwds[slot].expire_days = Get_Unix_Time() + (days * 86400) + (hours * 3600);
                    EEPROM_Save_Temp_Pwds();
                    
                    char reply[128];
                    sprintf(reply, "{\"type\":\"temp_pwd_status\",\"t\":%u,\"action\":\"add\",\"status\":\"success\",\"pwd\":\"%s\",\"days\":%d,\"hours\":%d}", 
                            (unsigned int)(HAL_GetTick() % 100000), pwd, days, hours);
                    osDelay(1500); 
                    WIFI_Upload_JSON(reply);
                } else {
                    osDelay(1500);
                    char reply[128];
                    sprintf(reply, "{\"type\":\"error\",\"t\":%u,\"msg\":\"Temp PWD Array Full\"}", (unsigned int)(HAL_GetTick() % 100000));
                    WIFI_Upload_JSON(reply);
                }
            }
            else if (strstr(json_start, "\"cmd\":\"del_temp_pwd\"")) {
                char pwd[10] = {0};
                char *pwd_ptr = strstr(json_start, "\"pwd\":\"");
                if (pwd_ptr) sscanf(pwd_ptr + 7, "%[^\"]", pwd);
                
                for(int i = 0; i < MAX_TEMP_PWDS; i++) {
                    if(g_temp_pwds[i].valid == 1 && strcmp(g_temp_pwds[i].pwd, pwd) == 0) {
                        g_temp_pwds[i].valid = 0;
                    }
                }
                EEPROM_Save_Temp_Pwds();
                char reply[128];
                sprintf(reply, "{\"type\":\"temp_pwd_status\",\"t\":%u,\"action\":\"del\",\"status\":\"success\",\"pwd\":\"%s\"}", (unsigned int)(HAL_GetTick() % 100000), pwd);
                osDelay(1500); 
                WIFI_Upload_JSON(reply);
            }
            else if (strstr(json_start, "\"cmd\":\"clear_all_temp_pwd\"")) {
                printf(">>> App CMD: Clear All Temp PWDs <<<\r\n");
                
                for(int i = 0; i < MAX_TEMP_PWDS; i++) {
                    g_temp_pwds[i].valid = 0;
                }
                EEPROM_Save_Temp_Pwds();
                
                char reply[128];
                sprintf(reply, "{\"type\":\"temp_pwd_status\",\"t\":%u,\"action\":\"clear_all\",\"status\":\"success\"}", (unsigned int)(HAL_GetTick() % 100000));
                
                osDelay(1500); 
                WIFI_Upload_JSON(reply);
            }
            // ============================================
            //  查询临时密码列表 
            // ============================================
           else if (strstr(json_start, "\"cmd\":\"query_temp_pwds\"")) 
            {
                uint32_t current_ts = Get_Unix_Time(); // 获取当前绝对时间戳
                char reply[200];
                char pwd_data[100] = {0}; // 用于存放拼装字符串，如 "123456-3600,654321-7200"
                
                int is_first = 1;
                for(int i = 0; i < MAX_TEMP_PWDS; i++) {
                    if(g_temp_pwds[i].valid == 1) {
                        uint32_t remain_sec = (g_temp_pwds[i].expire_days > current_ts) ? (g_temp_pwds[i].expire_days - current_ts) : 0;
                        
                        char temp_item[24];
                        if(!is_first) {
                            sprintf(temp_item, ",%s-%u", g_temp_pwds[i].pwd, remain_sec);
                        } else {
                            sprintf(temp_item, "%s-%u", g_temp_pwds[i].pwd, remain_sec);
                            is_first = 0;
                        }
                        strcat(pwd_data, temp_item);
                    }
                }
                
                
                //  强制延时1.5秒，防止触发巴法云 1秒1次 的限流被丢包
                osDelay(1200); 
                // 压缩 JSON: tpl代表 temp_pwd_list，d代表 data
                //  补上 "t": 时间戳，强制让 App 判定这是一条“全新”的消息
                sprintf(reply, "{\"type\":\"tpl\",\"t\":%u,\"d\":\"%s\"}", (unsigned int)(HAL_GetTick() % 100000), pwd_data);
                WIFI_Upload_JSON(reply);
            }
			
        }
        
        memset(wifi_rx_buf, 0, sizeof(wifi_rx_buf));
        wifi_rx_len = 0;
    }
}
