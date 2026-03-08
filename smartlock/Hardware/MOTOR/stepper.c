#include "stepper.h"
#include "cmsis_os.h"  // 包含 FreeRTOS 的头文件，我们要用 osDelay

// 28BYJ-48 步进电机四相八拍控制序列 (A -> AB -> B -> BC -> C -> CD -> D -> DA)
static const uint8_t stepper_seq[8][4] = {
    {1, 0, 0, 0},
    {1, 1, 0, 0},
    {0, 1, 0, 0},
    {0, 1, 1, 0},
    {0, 0, 1, 0},
    {0, 0, 1, 1},
    {0, 0, 0, 1},
    {1, 0, 0, 1}
};

// 停止输出，防止电机发热烧毁
void Stepper_Stop(void)
{
    HAL_GPIO_WritePin(MOTOR_IN1_GPIO_Port, MOTOR_IN1_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOTOR_IN2_GPIO_Port, MOTOR_IN2_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOTOR_IN3_GPIO_Port, MOTOR_IN3_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOTOR_IN4_GPIO_Port, MOTOR_IN4_Pin, GPIO_PIN_RESET);
}

/**
 * @brief 控制步进电机转动
 * @param degrees: 转动角度 (例如 90)
 * @param dir: 方向 (1 为正转，0 为反转)
 */
void Stepper_Rotate(uint16_t degrees, uint8_t dir)
{
    // 28BYJ-48 电机转一圈(360度)大约需要 4096 个节拍
    uint32_t steps = (uint32_t)degrees * 4096 / 360; 
    
    for(uint32_t i = 0; i < steps; i++)
    {
        uint8_t step_idx = dir ? (i % 8) : (7 - (i % 8)); // 判断正反转的数组索引
        
        HAL_GPIO_WritePin(MOTOR_IN1_GPIO_Port, MOTOR_IN1_Pin, stepper_seq[step_idx][0] ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_IN2_GPIO_Port, MOTOR_IN2_Pin, stepper_seq[step_idx][1] ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_IN3_GPIO_Port, MOTOR_IN3_Pin, stepper_seq[step_idx][2] ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_IN4_GPIO_Port, MOTOR_IN4_Pin, stepper_seq[step_idx][3] ? GPIO_PIN_SET : GPIO_PIN_RESET);
        
        osDelay(2); // 每个节拍延时 2ms，不能太快，否则电机会卡死嗡嗡响
    }
    Stepper_Stop(); // 转完必须断电，否则电机和驱动板会极其烫手！
}

// 开锁完整动作封装
void Stepper_OpenDoorAction(void)
{
    Stepper_Rotate(90, 1);  // 正转 90 度模拟开锁
    osDelay(5000);          // 门保持开启 5 秒钟
    Stepper_Rotate(90, 0);  // 反转 90 度模拟上锁
}

