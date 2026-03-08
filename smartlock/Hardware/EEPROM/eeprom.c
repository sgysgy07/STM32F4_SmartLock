#include "eeprom.h"
#include "i2c.h"  // 包含 hi2c1
#include <string.h>
#include <stdio.h>
#include "cmsis_os.h"
#define EEPROM_DEV_ADDR 0xA0

extern uint32_t Get_Unix_Time(void);

/* 【极其重要】底层单字节写入封装，完美避开 AT24C02 8字节翻页 Bug */
static void EEPROM_Write_Bytes(uint16_t Addr, const uint8_t *pData, uint16_t Size) 
{
    for(uint16_t i = 0; i < Size; i++) {
        HAL_I2C_Mem_Write(&hi2c1, EEPROM_DEV_ADDR, Addr + i, I2C_MEMADD_SIZE_8BIT, (uint8_t*)&pData[i], 1, 100);
        osDelay(5); // 写入每个字节必须延时 5ms
    }
}

/* ================== 密码逻辑 ================== */
void EEPROM_Init_Password(void) {
    char temp_pwd[PWD_MAX_LEN] = {0};
    EEPROM_Read_Password(temp_pwd);
    if ((uint8_t)temp_pwd[0] == 0xFF || temp_pwd[0] == '\0') {
        EEPROM_Save_Password("123456");
    }
    
    char admin_pwd[PWD_MAX_LEN] = {0};
    EEPROM_Read_Admin_Password(admin_pwd);
    if ((uint8_t)admin_pwd[0] == 0xFF || admin_pwd[0] == '\0') {
        EEPROM_Save_Admin_Password("888888");
    }
}

void EEPROM_Save_Password(const char* pwd) {
    EEPROM_Write_Bytes(EEPROM_ADDR_NORMAL_PWD, (uint8_t*)pwd, strlen(pwd) + 1);
    printf("EEPROM: Password Saved.\r\n");
}

void EEPROM_Read_Password(char* pwd) {
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_NORMAL_PWD, I2C_MEMADD_SIZE_8BIT, (uint8_t*)pwd, PWD_MAX_LEN - 1, 100);
    pwd[PWD_MAX_LEN - 1] = '\0'; 
}

void EEPROM_Save_Admin_Password(const char* pwd) {
    EEPROM_Write_Bytes(EEPROM_ADDR_ADMIN_PWD, (uint8_t*)pwd, strlen(pwd) + 1);
    printf("EEPROM: Admin Password Saved.\r\n");
}

void EEPROM_Read_Admin_Password(char* pwd) {
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_ADMIN_PWD, I2C_MEMADD_SIZE_8BIT, (uint8_t*)pwd, PWD_MAX_LEN - 1, 100);
    pwd[PWD_MAX_LEN - 1] = '\0'; 
}

/* ================== WiFi 逻辑 ================== */
void EEPROM_Save_WIFI(const char* ssid, const char* pwd) {
    EEPROM_Write_Bytes(EEPROM_ADDR_WIFI_SSID, (uint8_t*)ssid, strlen(ssid) + 1);
    EEPROM_Write_Bytes(EEPROM_ADDR_WIFI_PWD, (uint8_t*)pwd, strlen(pwd) + 1);
    printf("EEPROM: WiFi Credentials Saved.\r\n");
}

void EEPROM_Read_WIFI(char* ssid, char* pwd) {
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_WIFI_SSID, I2C_MEMADD_SIZE_8BIT, (uint8_t*)ssid, WIFI_SSID_MAX_LEN - 1, 100);
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_WIFI_PWD, I2C_MEMADD_SIZE_8BIT, (uint8_t*)pwd, WIFI_PWD_MAX_LEN - 1, 100);
    
    // 校验：如果是没写过的空芯片
    if ((uint8_t)ssid[0] == 0xFF) ssid[0] = '\0';
    if ((uint8_t)pwd[0] == 0xFF) pwd[0] = '\0';
    
    ssid[WIFI_SSID_MAX_LEN - 1] = '\0';
    pwd[WIFI_PWD_MAX_LEN - 1] = '\0';
}

/* ================== 【新增】安全模式与临时密码逻辑 ================== */
TempPwd_t g_temp_pwds[MAX_TEMP_PWDS];

void EEPROM_Init_Safe_Mode(void) {
    uint8_t mode = 0;
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_SAFE_MODE, I2C_MEMADD_SIZE_8BIT, &mode, 1, 100);
    if (mode == 0xFF) { // 如果是空芯片，初始化为 0 (普通模式)
        EEPROM_Save_Safe_Mode(0);
    }
}


void EEPROM_Save_Safe_Mode(uint8_t mode) {
    EEPROM_Write_Bytes(EEPROM_ADDR_SAFE_MODE, &mode, 1);
}

uint8_t EEPROM_Read_Safe_Mode(void) {
    uint8_t mode = 0;
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_SAFE_MODE, I2C_MEMADD_SIZE_8BIT, &mode, 1, 100);
    return (mode == 1) ? 1 : 0;
}

void EEPROM_Init_Temp_Pwds(void) {
    HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_TEMP_PWDS, I2C_MEMADD_SIZE_8BIT, (uint8_t*)g_temp_pwds, sizeof(g_temp_pwds), 200);
    
    uint8_t has_invalid_data = 0;
    for(int i=0; i<MAX_TEMP_PWDS; i++) {
        // 如果发现 valid 既不是 0 也不是 1，说明是杂码
        if(g_temp_pwds[i].valid > 1) {
            has_invalid_data = 1;
            break;
        }
    }

    if (has_invalid_data) {
        memset(g_temp_pwds, 0, sizeof(g_temp_pwds));
        EEPROM_Save_Temp_Pwds();
    }
}

void EEPROM_Save_Temp_Pwds(void) {
    EEPROM_Write_Bytes(EEPROM_ADDR_TEMP_PWDS, (uint8_t*)g_temp_pwds, sizeof(g_temp_pwds));
}

/* ================== 【新增】RFID IC卡 存储逻辑 ================== */

// 1. 查验卡片是否存在 (返回值：>=0 对应存放的卡槽位，-1 表示没找到)
int8_t EEPROM_Check_RFID_Card(uint8_t *uid) 
{
    uint8_t buf[5];
    for(int i = 0; i < MAX_RFID_CARDS; i++) 
    {
        // 每个卡位占用 5 字节：1字节标志位 + 4字节UID
        HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_RFID_CARDS + i*5, I2C_MEMADD_SIZE_8BIT, buf, 5, 100);
        
        if(buf[0] == 0xAA) { // 如果标志位是 0xAA，说明这个槽位存了有效的卡
            if(memcmp(&buf[1], uid, 4) == 0) {
                return i;    // UID 匹配成功！
            }
        }
    }
    return -1; // 遍历完都没找到
}

// 2. 添加新卡片 (返回值：>=0 成功，-1 槽位已满，-2 卡片已存在)
int8_t EEPROM_Add_RFID_Card(uint8_t *uid) 
{
    // 先检查是否已经录入过，防止重复录入
    if(EEPROM_Check_RFID_Card(uid) >= 0) return -2; 
    
    uint8_t flag;
    for(int i = 0; i < MAX_RFID_CARDS; i++) 
    {
        HAL_I2C_Mem_Read(&hi2c1, EEPROM_DEV_ADDR, EEPROM_ADDR_RFID_CARDS + i*5, I2C_MEMADD_SIZE_8BIT, &flag, 1, 100);
        
        if(flag != 0xAA) {   // 找到了一个空槽位 (或被删除的槽位)
            uint8_t buf[5];
            buf[0] = 0xAA;   // 写入有效标志
            memcpy(&buf[1], uid, 4); // 拷入 4位 UID
            
            // 调用底层的 EEPROM_Write_Bytes 存入
            EEPROM_Write_Bytes(EEPROM_ADDR_RFID_CARDS + i*5, buf, 5);
            return i;
        }
    }
    return -1; // 3 个槽位全都存满了
}

// 3. 一键清空所有卡片
void EEPROM_Clear_All_RFID_Cards(void) 
{
    uint8_t empty_flag = 0xFF;
    for(int i = 0; i < MAX_RFID_CARDS; i++) {
        // 只把标志位擦除为 0xFF，就相当于删除了
        EEPROM_Write_Bytes(EEPROM_ADDR_RFID_CARDS + i*5, &empty_flag, 1);
    }
}

// 覆盖指定卡槽 (slot 取值: 0, 1, 2 对应 Card 1, 2, 3)
void EEPROM_Write_RFID_Card_Slot(uint8_t slot, uint8_t *uid) 
{
    if(slot >= MAX_RFID_CARDS) return;
    
    uint8_t buf[5];
    buf[0] = 0xAA;           // 0xAA 代表这个槽位存了有效卡片
    memcpy(&buf[1], uid, 4); // 拷入 4位 UID
    
    // 写入 EEPROM 对应的地址区间
    EEPROM_Write_Bytes(EEPROM_ADDR_RFID_CARDS + slot * 5, buf, 5);
}

// 校验临时密码的函数
int8_t EEPROM_Check_Temp_Pwd(const char* input_pwd) 
{
    uint32_t current_ts = Get_Unix_Time(); // 获取此刻的时间戳
    
    for(int i = 0; i < MAX_TEMP_PWDS; i++) {
        if(g_temp_pwds[i].valid == 1 && strcmp(g_temp_pwds[i].pwd, input_pwd) == 0) 
        {
            // 如果 当前时间 <= 过期时间，允许开门！
            if(current_ts <= g_temp_pwds[i].expire_days) {
                return i; 
            } else {
                // 【核心逻辑】：密码已过期，当场拦截并抹除！
                printf("Temp PWD %s Expired! Auto-deleting...\r\n", input_pwd);
                
                g_temp_pwds[i].valid = 0; 
                uint8_t flag = 0x00; 
                // 修改 EEPROM 中的有效位标志，将其彻底清除
                HAL_I2C_Mem_Write(&hi2c1, 0xA0, EEPROM_ADDR_TEMP_PWDS + i*12, I2C_MEMADD_SIZE_8BIT, &flag, 1, 100);
                HAL_Delay(5);
                
                return -1; // 返回验证失败
            }
        }
    }
    return -1; // 密码错误
}
