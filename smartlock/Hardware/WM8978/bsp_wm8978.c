/*
******************************************************************************
* @file    bsp_wm8978.c (基于 CubeMX HAL库 重构版)
* @author  fire / 优化适配: 智能门锁项目
* @brief   wm8978 纯驱动层 (剥离底层初始化，直接挂载 CubeMX 句柄)
******************************************************************************
*/
#include "bsp_wm8978.h"  
#include "mp3Player.h"
#include "main.h"
#include <stdio.h>
#include "cmsis_os.h"

/* === 【引入 CubeMX 生成的外设句柄】 === */
#include "i2c.h"
#include "i2s.h"

extern I2C_HandleTypeDef hi2c1; // 假设你的 WM8978 接在 I2C1
extern I2S_HandleTypeDef hi2s2; // 假设你的 WM8978 接在 I2S2



/* wm8978寄存器缓存 */
static uint16_t wm8978_RegCash[] = {
	0x000, 0x000, 0x000, 0x000, 0x050, 0x000, 0x140, 0x000,
	0x000, 0x000, 0x000, 0x0FF, 0x0FF, 0x000, 0x100, 0x0FF,
	0x0FF, 0x000, 0x12C, 0x02C, 0x02C, 0x02C, 0x02C, 0x000,
	0x032, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
	0x038, 0x00B, 0x032, 0x000, 0x008, 0x00C, 0x093, 0x0E9,
	0x000, 0x000, 0x000, 0x000, 0x003, 0x010, 0x010, 0x100,
	0x100, 0x002, 0x001, 0x001, 0x039, 0x039, 0x039, 0x039,
	0x001, 0x001
};

/* ========================================================================= */
/* 1. I2C 寄存器读写层                              */
/* ========================================================================= */

/**
  * @brief  向 WM8978 写入寄存器 (直接使用 CubeMX 的 hi2c1)
  */
/**
  * @brief  向 WM8978 写入寄存器 (直接使用 CubeMX 的 hi2c1)
  */
static uint8_t WM8978_I2C_WriteRegister(uint8_t RegisterAddr, uint16_t RegisterValue)
{	
    uint8_t data[2];
    
    /* WM8978 的寄存器是 7位地址 + 9位数据 */
    data[0] = ((RegisterAddr << 1) & 0xFE) | ((RegisterValue >> 8) & 0x01);
    data[1] = RegisterValue & 0xFF;
    
    // 【核心修复】：增加 15 次重试机制。如果 I2C 正被触摸屏霸占，就等它用完再发！
    for (int i = 0; i < 15; i++)
    {
        if(HAL_I2C_Master_Transmit(&hi2c1, WM8978_SLAVE_ADDRESS, data, 2, 50) == HAL_OK) {
            return 1; // 写入成功
        }
        osDelay(2); // 让出 CPU 等待 2ms 再试
    }
    
    // 如果重试 15 次都失败，必定是在串口报错，绝不默默当哑巴！
    printf("WM8978 I2C Write ERROR! Bus Collision on Addr: %d\r\n", RegisterAddr);
    return 0;  
}

static uint16_t wm8978_ReadReg(uint8_t _ucRegAddr) {
	return wm8978_RegCash[_ucRegAddr];
}

static uint8_t wm8978_WriteReg(uint8_t _ucRegAddr, uint16_t _usValue) {
	uint8_t res = WM8978_I2C_WriteRegister(_ucRegAddr, _usValue);
	wm8978_RegCash[_ucRegAddr] = _usValue;
	return res;
}

/* ========================================================================= */
/* 2. 音频芯片控制应用层                            */
/* ========================================================================= */

uint8_t wm8978_Init(void)
{
    // 不再调用底层的 I2C 初始化，CubeMX 已经做好了
	return wm8978_Reset(); /* 硬件复位WM8978所有寄存器到缺省状态 */
}

void wm8978_SetOUT1Volume(uint8_t _ucVolume) {
	if (_ucVolume > VOLUME_MAX) _ucVolume = VOLUME_MAX;
	wm8978_WriteReg(52, _ucVolume | 0x00);
	wm8978_WriteReg(53, _ucVolume | 0x100);	
}

void wm8978_SetOUT2Volume(uint8_t _ucVolume) {
	if (_ucVolume > VOLUME_MAX) _ucVolume = VOLUME_MAX;
	wm8978_WriteReg(54, _ucVolume | 0x00);
	wm8978_WriteReg(55, _ucVolume | 0x100);	
}

uint8_t wm8978_ReadOUT1Volume(void) { return (uint8_t)(wm8978_ReadReg(52) & 0x3F ); }
uint8_t wm8978_ReadOUT2Volume(void) { return (uint8_t)(wm8978_ReadReg(54) & 0x3F ); }

void wm8978_OutMute(uint8_t _ucMute) {
	uint16_t usRegValue;
	if (_ucMute == 1) { /* 静音 */
		usRegValue = wm8978_ReadReg(52); usRegValue |= (1u << 6); wm8978_WriteReg(52, usRegValue);
		usRegValue = wm8978_ReadReg(53); usRegValue |= (1u << 6); wm8978_WriteReg(53, usRegValue);
		usRegValue = wm8978_ReadReg(54); usRegValue |= (1u << 6); wm8978_WriteReg(54, usRegValue);
		usRegValue = wm8978_ReadReg(55); usRegValue |= (1u << 6); wm8978_WriteReg(55, usRegValue);
	} else { /* 取消静音 */
		usRegValue = wm8978_ReadReg(52); usRegValue &= ~(1u << 6); wm8978_WriteReg(52, usRegValue);
		usRegValue = wm8978_ReadReg(53); usRegValue &= ~(1u << 6); wm8978_WriteReg(53, usRegValue);
		usRegValue = wm8978_ReadReg(54); usRegValue &= ~(1u << 6); wm8978_WriteReg(54, usRegValue);
		usRegValue = wm8978_ReadReg(55); usRegValue &= ~(1u << 6); wm8978_WriteReg(55, usRegValue);
	}
}

void wm8978_PowerDown(void) {
	wm8978_Reset();	
}

void wm8978_CfgAudioIF(uint16_t _usStandard, uint8_t _ucWordLen) {
	uint16_t usReg = 0;
	if (_usStandard == 0x0000) usReg |= (2 << 3); // I2S
	else if (_usStandard == 0x0010) usReg |= (1 << 3); // MSB
	else if (_usStandard == 0x0020) usReg |= (0 << 3); // LSB
	else usReg |= (3 << 3); // PCM

	if (_ucWordLen == 24) usReg |= (2 << 5);
	else if (_ucWordLen == 32) usReg |= (3 << 5);
	else usReg |= (0 << 5);		/* 16bit */
	
	wm8978_WriteReg(4, usReg);
	wm8978_WriteReg(6, 0x000); // 被动时钟
}

void wm8978_CfgAudioPath(uint16_t _InPath, uint16_t _OutPath) {
	uint16_t usReg;
	if ((_InPath == IN_PATH_OFF) && (_OutPath == OUT_PATH_OFF)) {
		wm8978_PowerDown(); return;
	}

	usReg = (1 << 3) | (3 << 0);
	if ((_InPath & MIC_LEFT_ON) || (_InPath & MIC_RIGHT_ON)) usReg |= (1 << 4);
	wm8978_WriteReg(1, usReg);

	usReg = 0;
	if (_OutPath & EAR_LEFT_ON) usReg |= (1 << 7);
	if (_OutPath & EAR_RIGHT_ON) usReg |= (1 << 8);
	wm8978_WriteReg(2, usReg);

    /* R3 强制开启喇叭输出 LOUT2EN (Bit6) 和 ROUT2EN (Bit5) */
	usReg = 0;
	usReg |= ((1 << 6) | (1 << 5)); 
	if (_OutPath != OUT_PATH_OFF) usReg |= ((1 << 3) | (1 << 2));
	if (_InPath & DAC_ON) usReg |= ((1 << 1) | (1 << 0));
	wm8978_WriteReg(3, usReg);	

	usReg = 0 << 8;
	wm8978_WriteReg(44, usReg);	

	usReg = 0xFF; wm8978_WriteReg(15, usReg);	
	usReg = 0x1FF; wm8978_WriteReg(16, usReg);	

    /* R43 强制反相 ROUT2，用于驱动喇叭 */
	usReg = 0;
	usReg |= (1 << 4);	
	wm8978_WriteReg(43, usReg);

    /* R49 强制开启喇叭 1.5倍增益 (Bit2) 和 热保护 (Bit1) */
	usReg = 0;
	if (_InPath & DAC_ON) usReg |= ((1 << 6) | (1 << 5));
	usReg |=  ((1 << 2) | (1 << 1));	
	wm8978_WriteReg(49, usReg);

	usReg = 0;
	if (_InPath & DAC_ON) usReg |= (1 << 0);
	wm8978_WriteReg(50, usReg);
	wm8978_WriteReg(51, usReg);

	if (_InPath & DAC_ON) {
		wm8978_WriteReg(11, 255);
		wm8978_WriteReg(12, 255 | 0x100);
		wm8978_WriteReg(10, 0);
	} else {
		wm8978_WriteReg(11, 0);
		wm8978_WriteReg(12, 0 | 0x100);
	}
	
	wm8978_SetOUT2Volume(45); // 默认设置喇叭音量
}

uint8_t wm8978_Reset(void) {
	const uint16_t reg_default[] = {
	0x000, 0x000, 0x000, 0x000, 0x050, 0x000, 0x140, 0x000,
	0x000, 0x000, 0x000, 0x0FF, 0x0FF, 0x000, 0x100, 0x0FF,
	0x0FF, 0x000, 0x12C, 0x02C, 0x02C, 0x02C, 0x02C, 0x000,
	0x032, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
	0x038, 0x00B, 0x032, 0x000, 0x008, 0x00C, 0x093, 0x0E9,
	0x000, 0x000, 0x000, 0x000, 0x003, 0x010, 0x010, 0x100,
	0x100, 0x002, 0x001, 0x001, 0x039, 0x039, 0x039, 0x039,
	0x001, 0x001
	};
	uint8_t res = wm8978_WriteReg(0x00, 0);
	for (uint8_t i = 0; i < sizeof(reg_default)/2; i++) {
		wm8978_RegCash[i] = reg_default[i];
	}
	return res;
}

/* ========================================================================= */
/* 3. I2S 与 DMA 适配层 (接管 CubeMX 句柄)                   */
/* ========================================================================= */

/**
 * @brief  当音频文件采样率变化时，重新配置 I2S 频率
 */
void I2Sx_Mode_Config(const uint16_t _usStandard, const uint16_t _usWordLen, const uint32_t _usAudioFreq)
{
    // 停用 I2S
    __HAL_I2S_DISABLE(&hi2s2);
    
    // 只修改频率，其他保留 CubeMX 设置
    hi2s2.Init.AudioFreq = _usAudioFreq;
    HAL_I2S_Init(&hi2s2);
    __HAL_I2S_ENABLE(&hi2s2);
    
}


void I2S_Play_Start(void)
{      
    SET_BIT(hi2s2.Instance->CR2, SPI_CR2_TXDMAEN);
	
}

void I2S_Play_Stop(void)
{      
    CLEAR_BIT(hi2s2.Instance->CR2, SPI_CR2_TXDMAEN);
    HAL_DMA_Abort(hi2s2.hdmatx);
    __HAL_I2S_DISABLE(&hi2s2); // 停止 I2S 外设，防止它瞎空转！
}

/***************************** (END OF FILE) *********************************/

