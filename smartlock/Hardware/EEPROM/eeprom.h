#ifndef __EEPROM_H
#define __EEPROM_H

#include "main.h"
#include <stdint.h>

/* =========================================================
   EEPROM 内存地址规划 (AT24C02 总容量 256 字节)
   ========================================================= */
#define EEPROM_ADDR_NORMAL_PWD  0x00  // 普通密码 (0x00 ~ 0x0F, 16字节)
#define EEPROM_ADDR_ADMIN_PWD   0x10  // 管理员密码 (0x10 ~ 0x1F, 16字节)
#define EEPROM_ADDR_NEXT_FP_ID  0x20  // 指纹ID记录 (0x20 ~ 0x2F, 16字节预留)

/* ??【深度优化】压缩 WiFi 空间，释放一半内存 */
#define EEPROM_ADDR_WIFI_SSID   0x30  // WiFi账号 (0x30 ~ 0x4F, 32字节)
#define EEPROM_ADDR_WIFI_PWD    0x50  // ??【核心修改】WiFi密码起始地址往前移到 0x50 (0x50 ~ 0x6F, 32字节)

/* ??【全新开辟】连贯的 64 字节 IC 卡号存储区！ */
#define EEPROM_ADDR_RFID_CARDS  0x70  // 卡号存储区 (0x70 ~ 0xAF, 64字节)

/* 安全模式与临时密码存储区 (保持不变) */
#define EEPROM_ADDR_SAFE_MODE   0xB0  // 安全模式标志位 (0xB0, 1字节)
#define EEPROM_ADDR_TEMP_PWDS   0xC0  // 临时密码组起始 (0xC0 ~ 0xFB, 60字节)

#define MAX_TEMP_PWDS 5         // 最大临时密码容量5个
#define PWD_MAX_LEN 16          // 密码最大长度
#define WIFI_SSID_MAX_LEN 32    // wifi名32位
#define WIFI_PWD_MAX_LEN 32     // wifi密码32位
#define MAX_RFID_CARDS 3        //暂定支持 3 张卡 (每张卡5字节，最多其实能存12张)

/* 临时密码结构体 */
typedef struct {
    uint8_t valid;        // 1表示有效，0表示空闲
    char pwd[7];          // 6位密码 + 结束符
    uint32_t expire_days; // 绝对过期天数
} TempPwd_t;

extern TempPwd_t g_temp_pwds[MAX_TEMP_PWDS];

/* --- 密码接口 --- */
void EEPROM_Init_Password(void);
void EEPROM_Save_Password(const char* pwd);
void EEPROM_Read_Password(char* pwd);

void EEPROM_Save_Admin_Password(const char* pwd);
void EEPROM_Read_Admin_Password(char* pwd);

/* --- WiFi接口 --- */
void EEPROM_Save_WIFI(const char* ssid, const char* pwd);
void EEPROM_Read_WIFI(char* ssid, char* pwd);

/* --- 新增：安全模式与临时密码接口 --- */
void EEPROM_Init_Safe_Mode(void);
void EEPROM_Save_Safe_Mode(uint8_t mode);
uint8_t EEPROM_Read_Safe_Mode(void);

void EEPROM_Init_Temp_Pwds(void);
void EEPROM_Save_Temp_Pwds(void);

// 声明 IC 卡相关的读写接口
int8_t EEPROM_Check_RFID_Card(uint8_t *uid);
int8_t EEPROM_Add_RFID_Card(uint8_t *uid);
void   EEPROM_Clear_All_RFID_Cards(void);

// 声明指定卡槽覆盖函数
void EEPROM_Write_RFID_Card_Slot(uint8_t slot, uint8_t *uid);

#endif /* __EEPROM_H */
