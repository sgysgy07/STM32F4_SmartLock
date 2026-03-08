#ifndef __LOGGER_H
#define __LOGGER_H

#include "main.h"

/* * 核心业务上报函数
 * type: 事件类型，如 "unlock" (开锁), "alarm" (报警), "new_fp" (新指纹), "status" (状态)
 * method: 开锁方式，如 "fp" (指纹), "pwd" (密码), "app" (远程), "card" (刷卡)。非开锁填 ""
 * id: 用户ID号 (普通指纹ID/密码号)，普通密码传0，远程传0，刷卡传0
 * extra_msg: 附加文本说明（仅支持纯英文/拼音，不要传中文防止JSON解析错误）
 */
void System_Report_Event(const char* type, const char* method, uint16_t id, const char* extra_msg);

/* 底层双备份接口（如果外部不需要直接调用，可以只放在 .c 里） */
void SD_Record_Log(const char* json_str);
void WIFI_Upload_JSON(const char *json_str);
void Execute_Pending_Log(void);

#endif /* __LOGGER_H */



