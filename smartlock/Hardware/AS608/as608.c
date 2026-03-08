#include "as608.h"
#include "usart.h" // 包含 huart2
#include <stdio.h>
#include <string.h>
#include "ui_lock.h"

/* 定义指纹模块的接收缓冲区 */
uint8_t AS608_RX_Buf[AS608_RX_MAX_LEN]; 
volatile uint16_t AS608_RX_Len = 0;      

/* --- 内部状态变量，用于管理比对流程 --- */
static FP_Step_t current_fp_step = STEP_COMP_GET_IMG;
FP_Mode_t current_fp_mode = FP_MODE_COMPARE; // 默认是开门比对模式
uint16_t  enroll_target_id = 0;              // 准备录入的指纹目标 ID 号
uint16_t  match_id = 0;                      // 供 freertos.c 读取

extern void WIFI_Upload_JSON(const char *json_str);

/* =========================================================
 * [核心修复] 封装：彻底复位并重启 DMA 接收
 * 解决阻塞接收超时导致的 RxState 卡死，以及清除遗留的溢出/空闲标志
 * ========================================================= */
void AS608_Restore_DMA(void)
{
    HAL_UART_AbortReceive(&huart2);            // 1. 强行终止并重置卡死的串口状态机
    __HAL_UART_CLEAR_OREFLAG(&huart2);         // 2. 清除溢出错误标志
    __HAL_UART_CLEAR_IDLEFLAG(&huart2);        // 3. 【关键】清除空闲标志，防止一开中断就误触发

    memset((void*)AS608_RX_Buf, 0, AS608_RX_MAX_LEN); // 4. 彻底清空缓存
    AS608_RX_Len = 0;

    __HAL_UART_ENABLE_IT(&huart2, UART_IT_IDLE); // 5. 重新开启空闲中断与 DMA 监听
    HAL_UART_Receive_DMA(&huart2, (uint8_t*)AS608_RX_Buf, AS608_RX_MAX_LEN);
}

/* 初始化 AS608 相关的底层外设 */
void AS608_Init(void)
{
    // 开启串口2的空闲中断
    __HAL_UART_ENABLE_IT(&huart2, UART_IT_IDLE);
  
    // 开启串口2的 DMA 接收，数据存入 AS608_RX_Buf
    HAL_UART_Receive_DMA(&huart2, AS608_RX_Buf, AS608_RX_MAX_LEN);
}

/* =========================================================
 * 封装：发送 GetImage 指令
 * ========================================================= */
void AS608_Send_GetImage(void)
{
    // 只有在“非录入模式”下，才强制切回开门比对模式。
    // 如果系统当前正处于 FP_MODE_ENROLL 录入状态，绝对不能破坏它的状态机流转！
    if (current_fp_mode != FP_MODE_ENROLL) 
    {
        current_fp_mode = FP_MODE_COMPARE;    
        current_fp_step = STEP_COMP_GET_IMG;
    }
    
    uint8_t AS608_Cmd_GetImage[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x01, 0x00, 0x05};
    HAL_UART_Transmit(&huart2, AS608_Cmd_GetImage, sizeof(AS608_Cmd_GetImage), 100);
    printf("AS608: Sent GetImage\r\n");
}

/* 封装：发送 GenChar 指令 */
void AS608_Send_GenChar(uint8_t BufferID)
{
    uint8_t cmd[13] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x02, BufferID, 0x00, 0x00};
    uint16_t sum = 0x01 + 0x00 + 0x04 + 0x02 + BufferID;
    cmd[11] = (sum >> 8) & 0xFF; 
    cmd[12] = sum & 0xFF;        
    HAL_UART_Transmit(&huart2, cmd, sizeof(cmd), 100);
    printf("AS608: Sent GenChar to Buffer %d\r\n", BufferID);
}

/* 封装：发送 Search 指令 */
void AS608_Send_Search(uint8_t BufferID, uint16_t StartPage, uint16_t PageNum)
{
    uint8_t cmd[17] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x08, 0x04, BufferID, 
                       (StartPage >> 8) & 0xFF, StartPage & 0xFF, 
                       (PageNum >> 8) & 0xFF, PageNum & 0xFF, 0x00, 0x00};
    uint16_t sum = 0x01 + 0x00 + 0x08 + 0x04 + BufferID + cmd[11] + cmd[12] + cmd[13] + cmd[14];
    cmd[15] = (sum >> 8) & 0xFF;
    cmd[16] = sum & 0xFF;
    HAL_UART_Transmit(&huart2, cmd, sizeof(cmd), 100);
    printf("AS608: Sent Search\r\n");
}

/* 内部工具函数：解析确认码 */
uint8_t AS608_Get_Result(uint16_t *pMatchID, uint16_t *pMatchScore)
{
    uint8_t confirm_code = 0xFF; // 默认为错误码
    
    // 1. 解析收到的数据
    if (AS608_RX_Len >= 12 && AS608_RX_Buf[0] == 0xEF && AS608_RX_Buf[1] == 0x01) {
        confirm_code = AS608_RX_Buf[9];
        if (confirm_code == 0x00 && AS608_RX_Len >= 16) {
            if (pMatchID)    *pMatchID    = (AS608_RX_Buf[10] << 8) | AS608_RX_Buf[11];
            if (pMatchScore) *pMatchScore = (AS608_RX_Buf[12] << 8) | AS608_RX_Buf[13];
        }
    }
    
    // 2. 无论对错，强制终止当前 DMA 接收，防止错位卡死
    HAL_UART_AbortReceive(&huart2); 
    
    // 3. 清除缓存
    memset(AS608_RX_Buf, 0, AS608_RX_MAX_LEN);
    AS608_RX_Len = 0; // 必须手动清零
    
    // 4. 【核心修复】：清理串口底层寄存器，强行清除 ORE/NE/FE 等因杂波引起的错误标志
    // STM32F4 清除这些错误的硬件标准动作：先读 SR，再读 DR
    volatile uint32_t tmpreg = huart2.Instance->SR;
    tmpreg = huart2.Instance->DR;
    (void)tmpreg;
    
    // 使用 HAL 库宏作为双保险清除 ORE (溢出错误)
    __HAL_UART_CLEAR_OREFLAG(&huart2); 
    
    // 5. 重新开启空闲中断与 DMA 接收，准备接下一包有效数据
    __HAL_UART_ENABLE_IT(&huart2, UART_IT_IDLE);
    HAL_UART_Receive_DMA(&huart2, AS608_RX_Buf, AS608_RX_MAX_LEN);
    
    return confirm_code;
}
/* =========================================================
 * [核心逻辑] AS608_Check_And_Run_Logic
 * 返回值说明：
 * 0: 流程中
 * 1: 开门成功
 * 2: 开门失败 (密码错误)
 * 3: 图像读取异常 (重试)
 * 4: 录入成功
 * 5: 录入失败
 * ========================================================= */
uint8_t AS608_Check_And_Run_Logic(void)
{
    uint16_t match_score = 0;
    uint8_t result_status = 0;
    
    // 解析当前收到的包
    uint8_t confirm = AS608_Get_Result(&match_id, &match_score);
    
    // 【核心免疫】：如果是幽灵空包 (0xFF)，说明根本没收到合法指令包。
    // 直接当做没发生，绝不打印错误，也绝不破坏录入状态机！
    if (confirm == 0xFF) {
        return 0;
    }
    
    if (confirm == 0x00) 
    {
        /* ==================== 1. 比对模式 ==================== */
        if (current_fp_mode == FP_MODE_COMPARE) 
        {
            switch (current_fp_step) 
            {
                case STEP_COMP_GET_IMG:
                    AS608_Send_GenChar(1);
                    current_fp_step = STEP_COMP_GEN_CHAR;
                    break;
                case STEP_COMP_GEN_CHAR:
                    AS608_Send_Search(1, 0, 300);
                    current_fp_step = STEP_COMP_SEARCH;
                    break;
                case STEP_COMP_SEARCH:
                    printf("\r\n[MATCH] ID: %d, Score: %d\r\n", match_id, match_score);
                    result_status = 1;
                    current_fp_step = STEP_COMP_GET_IMG; 
                    break;
                default:
                    current_fp_step = STEP_COMP_GET_IMG;
                    break;
            }
        }
        /* ==================== 2. 录入模式 ==================== */
        else if (current_fp_mode == FP_MODE_ENROLL)
        {
            switch (current_fp_step) 
            {
                case STEP_ENR_GET_IMG1: // 第一次取图成功
                    AS608_Send_GenChar(1);
                    current_fp_step = STEP_ENR_GEN_CHAR1;
                    break;
                    
                case STEP_ENR_GEN_CHAR1: // 第一次特征生成成功
                    printf("\r\n>>> First enroll success! Lift finger and press again... <<<\r\n");
                    ui_show_enroll_msg(1); // 【UI联动】：提示抬起并再次按压
                    current_fp_step = STEP_ENR_GET_IMG2; 
                    break;
                    
                case STEP_ENR_GET_IMG2: // 第二次取图成功
                    AS608_Send_GenChar(2);
                    current_fp_step = STEP_ENR_GEN_CHAR2;
                    break;
                    
                case STEP_ENR_GEN_CHAR2: // 第二次特征生成成功
                    AS608_Send_RegModel(); // 合成模板
                    current_fp_step = STEP_ENR_REG_MODEL;
                    break;
                    
                case STEP_ENR_REG_MODEL: // 合成模板成功
                    AS608_Send_StoreChar(1, enroll_target_id); // 保存
                    current_fp_step = STEP_ENR_STORE;
                    break;
                    
                case STEP_ENR_STORE: // 保存成功
                    printf("\r\n>>> Success! Fingerprint saved to ID: %d <<<\r\n", enroll_target_id);
                    ui_show_enroll_msg(2); // 【UI联动】：提示录入成功
                    current_fp_mode = FP_MODE_COMPARE; 
                    current_fp_step = STEP_COMP_GET_IMG;
                    result_status = 4; // 返回4，通知freertos录入成功
                    break;
                    
                default:
                    current_fp_mode = FP_MODE_COMPARE;
                    current_fp_step = STEP_COMP_GET_IMG;
                    break;
            }
        }
    }
    else 
    {
        // ==================== 出错处理 ====================
        if (confirm == 0x09 && current_fp_step == STEP_COMP_SEARCH) {
            printf("\r\n[FAIL] Fingerprint Not Found!\r\n");
            result_status = 2; // 指纹不匹配 (密码错误)
            current_fp_mode = FP_MODE_COMPARE;
            current_fp_step = STEP_COMP_GET_IMG;
        } 
        else 
        {
            printf("AS608 Error! Code: 0x%02X\r\n", confirm);
            result_status = 3; // 没按好、图像太乱等
            
            if (current_fp_mode == FP_MODE_ENROLL) {
                // 仅当发生了两次按压指纹差异过大 (0x0A) 的致命错误时，才判定录入失败
                if (confirm == 0x0A) { 
                    ui_show_enroll_msg(3); // 【UI联动】：提示录入失败
                    result_status = 5;     // 返回5，通知freertos录入失败
                    current_fp_mode = FP_MODE_COMPARE;
                    current_fp_step = STEP_COMP_GET_IMG;
                }
            } 
            else 
            {
                // 平时开锁模式下出错，直接打回原形
                current_fp_mode = FP_MODE_COMPARE;
                current_fp_step = STEP_COMP_GET_IMG;
            }
        }
    }
    
    return result_status;
}

/* =========================================================
 * 函数：AS608_Send_RegModel
 * 功能：将特征缓冲区 1 和 2 里的特征合并成一个高精度模板
 * ========================================================= */
void AS608_Send_RegModel(void)
{
    uint8_t cmd[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x05, 0x00, 0x09};
    HAL_UART_Transmit(&huart2, cmd, sizeof(cmd), 100);
    printf("AS608: Sent RegModel (Merge templates)\r\n");
}

/* =========================================================
 * 函数：AS608_Send_StoreChar
 * 功能：将合并后的模板储存到 AS608 内部 Flash 的指定 PageID 中
 * ========================================================= */
void AS608_Send_StoreChar(uint8_t BufferID, uint16_t PageID)
{
    uint8_t cmd[15] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x06, 0x06, BufferID, 
                       (PageID >> 8) & 0xFF, PageID & 0xFF, 0x00, 0x00};
    
    uint16_t sum = 0x01 + 0x00 + 0x06 + 0x06 + BufferID + cmd[11] + cmd[12];
    cmd[13] = (sum >> 8) & 0xFF;
    cmd[14] = sum & 0xFF;
    
    HAL_UART_Transmit(&huart2, cmd, sizeof(cmd), 100);
    printf("AS608: Sent StoreChar to ID: %d\r\n", PageID);
}

/* =========================================================
 * 封装：发送 DeletChar 指令 (删除指定 ID 的指纹)
 * ========================================================= */
void AS608_Send_DeleteChar(uint16_t PageID, uint16_t N)
{
    uint8_t cmd[16] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x07, 0x0C};
    cmd[10] = (PageID >> 8) & 0xFF;
    cmd[11] = PageID & 0xFF;
    cmd[12] = (N >> 8) & 0xFF;
    cmd[13] = N & 0xFF;
    
    uint16_t sum = 0;
    for(int i=6; i<=13; i++) sum += cmd[i];
    cmd[14] = (sum >> 8) & 0xFF;
    cmd[15] = sum & 0xFF;

    FP_Mode_t old_mode = current_fp_mode;
    current_fp_mode = FP_MODE_IDLE; 
    AS608_RX_Len = 0; 

    HAL_UART_Transmit(&huart2, cmd, 16, 100);
    HAL_Delay(100); 
    
    // 【核心修复】：阻塞完成后立刻强行恢复 DMA
    AS608_Restore_DMA();
    
    current_fp_mode = old_mode;
    printf("AS608: Sent DeleteChar ID: %d, Count: %d\r\n", PageID, N);
}

/* =========================================================
 * 封装：强制打断并取消录入操作 (超时熄屏时调用)
 * ========================================================= */
void AS608_Cancel_Enroll(void)
{
    if (current_fp_mode == FP_MODE_ENROLL) {
        current_fp_mode = FP_MODE_COMPARE;
        current_fp_step = STEP_COMP_GET_IMG;
        printf("AS608: Enroll aborted due to timeout.\r\n");
    }
}

/* =========================================================
 * 封装：读取指纹库中已存储的有效模板总数 (0x1D)
 * ========================================================= */
uint16_t AS608_Get_Valid_Template_Num(void)
{
    uint16_t valid_num = 0;
    uint8_t rx_buf[16] = {0};

    // 1. 临时停止 DMA 和空闲中断
    __HAL_UART_DISABLE_IT(&huart2, UART_IT_IDLE);
    HAL_UART_AbortReceive(&huart2);

    // 2. 发送 0x1D 指令
    uint8_t cmd[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x1D, 0x00, 0x21};
    HAL_UART_Transmit(&huart2, cmd, sizeof(cmd), 100);
    
    // 3. 阻塞接收
    HAL_UART_Receive(&huart2, rx_buf, 14, 200); 

    if(rx_buf[6] == 0x07 && rx_buf[9] == 0x00) {
        valid_num = (rx_buf[10] << 8) | rx_buf[11];
    }

    // 【核心修复】：用封装函数安全恢复 DMA，铲除死锁隐患
    AS608_Restore_DMA();

    return valid_num;
}

/* =========================================================
 * 封装：读取指纹库索引表并自动寻找最小空闲 ID (0x1F)
 * ========================================================= */
uint16_t AS608_Get_Empty_ID(void)
{
    uint16_t empty_id = 0xFFFF;
    uint8_t rx_buf[48] = {0};
    
    // 临时停止 DMA 和空闲中断
    __HAL_UART_DISABLE_IT(&huart2, UART_IT_IDLE);
    HAL_UART_AbortReceive(&huart2);

    /* --- 第一步：查询 Page 0 --- */
    uint8_t cmd_page0[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x1F, 0x00, 0x00, 0x24};
    HAL_UART_Transmit(&huart2, cmd_page0, sizeof(cmd_page0), 100);
    HAL_UART_Receive(&huart2, rx_buf, 44, 500); 

    if(rx_buf[6] == 0x07 && rx_buf[9] == 0x00) 
    {
        for(int i = 1; i <= 255; i++) {
            uint8_t byte_idx = 10 + (i / 8);
            uint8_t bit_idx = i % 8;
            if((rx_buf[byte_idx] & (1 << bit_idx)) == 0) {
                empty_id = i;
                break; 
            }
        }
    }

    /* --- 第二步：查询 Page 1 --- */
    if(empty_id == 0xFFFF)
    {
        memset(rx_buf, 0, sizeof(rx_buf));
        uint8_t cmd_page1[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x1F, 0x01, 0x00, 0x25};
        HAL_UART_Transmit(&huart2, cmd_page1, sizeof(cmd_page1), 100);
        HAL_UART_Receive(&huart2, rx_buf, 44, 500);

        if(rx_buf[6] == 0x07 && rx_buf[9] == 0x00) {
            for(int i = 0; i <= 43; i++) { 
                uint8_t byte_idx = 10 + (i / 8);
                uint8_t bit_idx = i % 8;
                if((rx_buf[byte_idx] & (1 << bit_idx)) == 0) {
                    empty_id = 256 + i;
                    break;
                }
            }
        }
    }

    // 【核心修复】：用封装函数安全恢复 DMA，铲除死锁隐患
    AS608_Restore_DMA();
    
    return empty_id;
}

/* 模式切换函数 */
void AS608_Start_Enroll(uint16_t new_id)
{
    current_fp_mode = FP_MODE_ENROLL; 
    enroll_target_id = new_id;        
    current_fp_step = STEP_ENR_GET_IMG1; 
    printf("\r\n--- Entering ENROLL Mode for ID: %d ---\r\n", new_id);
    printf("Please press your finger...\r\n");
}

/* =========================================================
 * 封装：唤醒指纹模块 (屏蔽 DMA 干扰版)
 * ========================================================= */
void AS608_WakeUp(void)
{
    // 1. 关门打狗：暂时关闭空闲中断和 DMA，不让乱码触发系统的状态机
    __HAL_UART_DISABLE_IT(&huart2, UART_IT_IDLE);
    HAL_UART_AbortReceive(&huart2);

    // 2. 踢它一脚：发送一个 dummy 字节唤醒模块
    uint8_t dummy = 0x00;
    HAL_UART_Transmit(&huart2, &dummy, 1, 100);
    
    // 3. 给足起床时间：模块启动大约需要 200~300ms，我们给 300ms
    HAL_Delay(300); 
    
    // 4. 清理眼屎：此时硬件串口的数据寄存器里肯定卡着一个幽灵 '00'
    // 我们用普通的轮询接收把这段时间的垃圾数据全部抽干，防止它残留
    uint8_t trash;
    while (HAL_UART_Receive(&huart2, &trash, 1, 10) == HAL_OK) {
        // 读出来直接丢弃
    }
    
    // 5. 顺手清除一下底层的溢出错误标志，防止假死
    __HAL_UART_CLEAR_OREFLAG(&huart2);

    // 6. 模块彻底稳定，重新开启 DMA，准备迎接后续真正的 GetImage 数据包！
    AS608_Restore_DMA();
    
    printf("AS608: Sent Hardware WakeUp Signal & Cleared DMA Glitch\r\n");
}
// =========================================================
// 查询硬件库中所有有效指纹，并上传给 App
// =========================================================
void AS608_Query_And_Upload_FP_List(void)
{
    uint8_t rx_buf[48] = {0};
    char json_buf[256];
    char array_buf[128] = "["; 
    
    // 临时掐断 DMA 接收防止混包
    __HAL_UART_DISABLE_IT(&huart2, UART_IT_IDLE);
    HAL_UART_AbortReceive(&huart2);

    /* 查 Page 0 (ID 0 ~ 255) */
    uint8_t cmd_page0[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x1F, 0x00, 0x00, 0x24};
    HAL_UART_Transmit(&huart2, cmd_page0, sizeof(cmd_page0), 100);
    HAL_UART_Receive(&huart2, rx_buf, 44, 500);

    if(rx_buf[6] == 0x07 && rx_buf[9] == 0x00) {
        for(int i = 0; i <= 255; i++) { 
            uint8_t byte_idx = 10 + (i / 8);
            uint8_t bit_idx = i % 8;
            if((rx_buf[byte_idx] & (1 << bit_idx)) != 0) { 
                sprintf(array_buf + strlen(array_buf), "%d,", i);
            }
        }
    }
    
    /* 查 Page 1 (ID 256 ~ 299) */
    memset(rx_buf, 0, sizeof(rx_buf));
    uint8_t cmd_page1[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x1F, 0x01, 0x00, 0x25};
    HAL_UART_Transmit(&huart2, cmd_page1, sizeof(cmd_page1), 100);
    HAL_UART_Receive(&huart2, rx_buf, 44, 500);

    if(rx_buf[6] == 0x07 && rx_buf[9] == 0x00) {
        for(int i = 0; i <= 43; i++) { 
            uint8_t byte_idx = 10 + (i / 8);
            uint8_t bit_idx = i % 8;
            if((rx_buf[byte_idx] & (1 << bit_idx)) != 0) {
                sprintf(array_buf + strlen(array_buf), "%d,", 256 + i);
            }
        }
    }
    
    // 【核心修复】：用封装函数安全恢复 DMA
    AS608_Restore_DMA();
    
    // 将数组收尾并转为 JSON
    int len = strlen(array_buf);
    if (len > 1 && array_buf[len-1] == ',') array_buf[len-1] = ']'; 
    else strcat(array_buf, "]"); 
    
    sprintf(json_buf, "{\"type\":\"fp_list\",\"data\":%s}", array_buf);
    WIFI_Upload_JSON(json_buf); 
}
