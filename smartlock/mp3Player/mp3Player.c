/*
******************************************************************************
* @file    mp3Player.c (基于 CubeMX HAL库 重构版)
* @author  fire / 优化适配: 智能门锁项目
* @brief   WM8978放音功能测试+mp3解码
******************************************************************************
*/
#include <stdio.h>
#include <string.h>

/* === 引入 CubeMX 相关头文件 === */
#include "main.h"
#include "i2s.h"       // 引入 hi2s2 句柄用于 DMA 状态查询
#include "fatfs.h"     // 引入 CubeMX 生成的 FatFs 库

#include "bsp_wm8978.h"
#include "mp3Player.h"
#include "mp3dec.h"

extern I2S_HandleTypeDef hi2s2; // 使用 CubeMX 生成的 I2S2 句柄

/* 推荐使用以下格式mp3文件：
 * 采样率：44100Hz
 * 声  道：2
 * 比特率：320kbps
 */

#define MP3BUFFER_SIZE  2304		
#define INPUTBUF_SIZE   3000	

static HMP3Decoder		Mp3Decoder;			/* mp3解码器指针	*/
static MP3FrameInfo		Mp3FrameInfo;		/* mP3帧信息  */
static MP3_TYPE mp3player;         /* mp3播放设备 */

volatile uint8_t Isread=0;           /* DMA传输完成标志 */
volatile uint8_t g_abort_playback = 0; /* 全局语音打断标志位 */
static uint8_t bufflag=0;          /* 数据缓存区选择标志 */

uint32_t led_delay=0;

uint8_t inputbuf[INPUTBUF_SIZE]={0};        /* 解码输入缓冲区，1940字节为最大MP3帧大小  */
static short outbuffer[2][MP3BUFFER_SIZE];  /* 解码输出缓冲区，也是I2S输入数据 */

FIL file;											/* file objects */
FRESULT result; 
UINT bw;             					/* File R/W count */

/* 仅允许本文件内调用的函数声明 */
void MP3Player_I2S_DMA_TX_Callback(void);

/**
  * @brief   MP3格式音频播放主程序
  * @param   mp3file: MP3文件在SD卡中的路径
  * @retval  无
  */
void mp3PlayerDemo(const char *mp3file)
{
	uint8_t *read_ptr=inputbuf;
	uint32_t frames=0;
	int err=0, i=0, outputSamps=0;	
	int	read_offset = 0;
	int	bytes_left = 0;
	
	mp3player.ucFreq = 0; // 强迫第一帧必定触发外设硬件初始化！(原来是 44K)
	mp3player.ucStatus = STA_IDLE;
	
	// 【喇叭驱动力】初始音量设大一点（最大63）
	mp3player.ucVolume = 55; 
	
	result = f_open(&file, mp3file, FA_READ);
	if(result != FR_OK)
	{
		printf(">>> MP3 FATAL: Cannot open %s! Error Code: %d <<<\r\n", mp3file, result);
		return;
	}
	
	uint32_t file_size = f_size(&file);
	printf(">>> MP3 Started: %s (Size: %u bytes) <<<\r\n", mp3file, file_size);
	
	if (file_size < 3000) {
	    printf(">>> MP3 WARNING: File too small! Might be corrupted. <<<\r\n");
	}
	Mp3Decoder = MP3InitDecoder();	
	if(Mp3Decoder == 0)
	{
		printf("初始化helix解码库设备失败\n");
		f_close(&file);
		return;
	}
	printf("初始化中...\n");
	
	HAL_Delay(10); 
	wm8978_Reset();

	// 配置WM8978路径：开启 DAC 和 喇叭 (SPK_ON)
	wm8978_CfgAudioPath(DAC_ON, SPK_ON);
	wm8978_SetOUT2Volume(mp3player.ucVolume);

	/* 飞利浦标准I2S接口，16bit */
	wm8978_CfgAudioIF(0x0000, 16); 
	
	I2S_Play_Stop();
	bufflag = 0;
	Isread = 0;
	
	mp3player.ucStatus = STA_PLAYING;
    result = f_read(&file, inputbuf, INPUTBUF_SIZE, &bw);
	if(result != FR_OK)
	{
		printf("读取%s失败 -> %d\r\n", mp3file, result);
		MP3FreeDecoder(Mp3Decoder);
		f_close(&file);
		return;
	}
	read_ptr = inputbuf;
	bytes_left = bw;

	while(mp3player.ucStatus == STA_PLAYING)
	{
		if (g_abort_playback == 1) 
        {
            printf("Abort flag detected, stopping %s...\r\n", mp3file);
            break; // 立刻跳出死循环，去执行底部的释放内存和关闭文件代码
        }
		read_offset = MP3FindSyncWord(read_ptr, bytes_left);
		if(read_offset < 0)
		{
			result = f_read(&file, inputbuf, INPUTBUF_SIZE, &bw);
			if(result != FR_OK|| bw == 0)
			{
				printf("读取%s失败 -> %d\r\n", mp3file, result);
				break;
			}
			read_ptr = inputbuf;
			bytes_left = bw;
			continue;
		}
		read_ptr += read_offset;
		bytes_left -= read_offset;
		if(bytes_left < 1024)
		{
			i = (uint32_t)(bytes_left) & 3;
			if(i) i = 4 - i;
			memcpy(inputbuf + i, read_ptr, bytes_left);
			read_ptr = inputbuf + i;
			result = f_read(&file, inputbuf + bytes_left + i, INPUTBUF_SIZE - bytes_left - i, &bw);
			if(result != FR_OK)
			{
				printf("读取%s失败 -> %d\r\n", mp3file, result);
				break;
			}
			bytes_left += bw;
		}
		
		err = MP3Decode(Mp3Decoder, &read_ptr, &bytes_left, outbuffer[bufflag], 0);
		frames++;	
		
		if (err != ERR_MP3_NONE)
		{
			switch (err)
			{
				case ERR_MP3_INDATA_UNDERFLOW:
					printf("ERR_MP3_INDATA_UNDERFLOW\r\n");
					result = f_read(&file, inputbuf, INPUTBUF_SIZE, &bw);
					read_ptr = inputbuf;
					bytes_left = bw;
					break;		
				case ERR_MP3_MAINDATA_UNDERFLOW:
					printf("ERR_MP3_MAINDATA_UNDERFLOW\r\n");
					break;		
				default:
					printf("UNKNOWN ERROR:%d\r\n", err);		
					if (bytes_left > 0)
					{
						bytes_left--;
						read_ptr++;
					}	
					break;
			}
			Isread = 1;
		}
		else
		{
			MP3GetLastFrameInfo(Mp3Decoder, &Mp3FrameInfo);
			outputSamps = Mp3FrameInfo.outputSamps;
			if (outputSamps > 0)
			{
				if (Mp3FrameInfo.nChans == 1)
				{
					for (i = outputSamps - 1; i >= 0; i--)
					{
						outbuffer[bufflag][i * 2] = outbuffer[bufflag][i];
						outbuffer[bufflag][i * 2 + 1] = outbuffer[bufflag][i];
					}
					outputSamps *= 2;
				}
			}
			
			if (Mp3FrameInfo.samprate != mp3player.ucFreq)
			{
				mp3player.ucFreq = Mp3FrameInfo.samprate;
				
//				printf(" \r\n Bitrate        %dKbps", Mp3FrameInfo.bitrate/1000);
//				printf(" \r\n Samprate       %dHz", mp3player.ucFreq);
				
				if(mp3player.ucFreq >= I2S_AUDIOFREQ_8K) // HAL库最低通常是8K
				{
					// 1. 安全停止之前可能遗留的 DMA 传输
					HAL_I2S_DMAStop(&hi2s2);
					
					// 2. 重新初始化 I2S 频率 (直接复用 CubeMX 的句柄)
					hi2s2.Init.AudioFreq = mp3player.ucFreq;
					HAL_I2S_Init(&hi2s2);
					
					// 3.  HAL 库函数启动双缓冲 DMA 循环传输！
					// outputSamps 是一帧(半个缓冲)的长度，乘以 2 正好是整个 outbuffer 数组的大小
					HAL_I2S_Transmit_DMA(&hi2s2, (uint16_t *)outbuffer, outputSamps * 2);
				}
				I2S_Play_Start();
			}
		}
		
		if(f_eof(&file))
		{
			printf("END\r\n");
			break;
		}	
		
		while(Isread == 0)
		{
			// 【神级防死锁】动态检测 I2S 硬件是否因为 SD 卡偶尔读取慢而发生了死锁
			if (__HAL_I2S_GET_FLAG(&hi2s2, I2S_FLAG_UDR)) 
			{
				// 【核心修复 2】：在 STM32F4 中，必须先读取 SR 再读取 DR 才能清除 UDR 标志！
                // 否则标志位永远存在，导致陷入无限循环，死死卡住整个系统！
                volatile uint32_t tmpreg = hi2s2.Instance->SR;
                tmpreg = hi2s2.Instance->DR;
                (void)tmpreg;
				HAL_I2S_DMAStop(&hi2s2); // 停止死锁的传输，内部会自动清空错误
				HAL_I2S_Transmit_DMA(&hi2s2, (uint16_t *)outbuffer, outputSamps * 2); // 满血复活
			}
			
			// 让出 CPU 时间片，保证触摸屏幕依然丝滑
			osDelay(1);
		}
		Isread = 0;
	}
	HAL_I2S_DMAStop(&hi2s2);
	I2S_Play_Stop();
	mp3player.ucStatus = STA_IDLE;
	MP3FreeDecoder(Mp3Decoder);
	f_close(&file);	
}

/* =======================================================
   【核心修复】使用 HAL 库标准的 DMA 双缓冲回调函数
   彻底抛弃旧的寄存器操作，完美接管 CubeMX 的中断！
   ======================================================= */

// DMA 传输完前半段 (buffer0) 时自动触发
void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if(hi2s->Instance == SPI2) {
        bufflag = 0; // 前一半发完了，让解码任务去填 buffer0
        Isread = 1;
    }
}

// DMA 传输完后半段 (buffer1) 时自动触发
void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if(hi2s->Instance == SPI2) {
        bufflag = 1; // 后一半发完了，让解码任务去填 buffer1
        Isread = 1;
    }
}


/***************************** (END OF FILE) *********************************/
