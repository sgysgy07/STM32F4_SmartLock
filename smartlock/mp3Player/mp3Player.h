#ifndef __MP3PLAYER_H__
#define __MP3PLAYER_H__

/* 引入 CubeMX 的核心头文件，完美支持所有基本类型和HAL库宏定义 */
#include "main.h" 

/* 播放器状态 */
enum
{
	STA_IDLE = 0,	/* 待机状态 */
	STA_PLAYING,	/* 放音状态 */
	STA_ERR,		/* 出错状态 */
};

/* 播放器控制结构体 */
typedef struct
{
	uint8_t ucVolume;			/* 当前放音音量 */
	uint8_t ucStatus;			/* 状态，0表示待机，1表示播放中，2 出错 */	
	uint32_t ucFreq;			/* 采样频率 */
} MP3_TYPE;	

/* 外部可调用的函数声明 */
void mp3PlayerDemo(const char *mp3file);
void MP3Player_I2S_DMA_TX_Callback(void);

#endif  /* __MP3PLAYER_H__ */
