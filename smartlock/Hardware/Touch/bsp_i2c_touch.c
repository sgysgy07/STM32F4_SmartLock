/**
  ******************************************************************************
  * @file    bsp_i2c_ee.c
  * @author  STMicroelectronics
  * @version V1.0
  * @date    2015-xx-xx
  * @brief   电容触摸屏的专用iic驱动
  ******************************************************************************
  * @attention
  *
  * 实验平台:野火  STM32 F407 开发板 
  * 论坛    :http://www.firebbs.cn
  * 淘宝    :https://fire-stm32.taobao.com
  *
  ******************************************************************************
  */ 

#include "bsp_i2c_touch.h"
#include "gt9xx.h"
#include "usart.h"
#include <stdio.h>

/* STM32 I2C 快速模式 */
#define I2C_Speed              400000

/* 这个地址只要与STM32外挂的I2C器件地址不一样即可 */
#define I2C_OWN_ADDRESS7      0x0A



static void Delay(__IO uint32_t nCount)
{
    volatile uint32_t i = nCount * 40; 
    for(; i != 0; i--);
}

/**
  * @brief  使能触摸屏中断
  * @param  无
  * @retval 无
  */
void I2C_GTP_IRQEnable(void)
{
  GPIO_InitTypeDef GPIO_InitStructure; 
  /*选择要控制的GPIO引脚*/															   
  GPIO_InitStructure.Pin = GTP_INT_GPIO_PIN;	
  /*设置引脚的输出类型为输入*/
  GPIO_InitStructure.Mode = GPIO_MODE_IT_RISING;	
  /*设置引脚为上拉模式*/
  GPIO_InitStructure.Pull  =  GPIO_NOPULL;
  /*设置引脚速率为高速 */   
  GPIO_InitStructure.Speed = GPIO_SPEED_HIGH; 
  /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
  HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);	
  /* 配置 EXTI 中断源 到key1 引脚、配置中断优先级*/
  HAL_NVIC_SetPriority(GTP_INT_EXTI_IRQ , 1, 1);
  /* 使能中断 */
  HAL_NVIC_EnableIRQ(GTP_INT_EXTI_IRQ );
}

/**
  * @brief  关闭触摸屏中断
  * @param  无
  * @retval 无
  */
void I2C_GTP_IRQDisable(void)
{
  GPIO_InitTypeDef GPIO_InitStructure;
  /*选择要控制的GPIO引脚*/															   
  GPIO_InitStructure.Pin = GTP_INT_GPIO_PIN;	
  /*设置引脚的输出类型为输入*/
  GPIO_InitStructure.Mode = GPIO_MODE_IT_RISING;	  
  /*设置引脚为上拉模式*/
  GPIO_InitStructure.Pull  =  GPIO_NOPULL;
  /*设置引脚速率为高速 */   
  GPIO_InitStructure.Speed = GPIO_SPEED_HIGH; 
  /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
  HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);	
  /* 配置 EXTI 中断源 、配置中断优先级*/
  HAL_NVIC_SetPriority(GTP_INT_EXTI_IRQ , 1, 1);
    /* 使能中断 */
  HAL_NVIC_DisableIRQ(GTP_INT_EXTI_IRQ );
}

///**已经使用cube设置
//  * @brief  触摸屏 I/O配置
//  * @param  无
//  * @retval 无
//  */
//static void I2C_GPIO_Config(void)
//{
//  GPIO_InitTypeDef GPIO_InitStructure;  
//  /*使能触摸屏使用的引脚的时钟*/
//  GTP_I2C_SCL_CLK();
//  GTP_I2C_SDA_CLK();
//  GTP_I2C_RST_CLK(); 
//  GTP_I2C_GTP_CLK();
//   /*选择要控制的GPIO引脚*/															   
//  GPIO_InitStructure.Pin = GTP_I2C_SCL_PIN;	
//  /*设置引脚的输出类型为输入*/
//  GPIO_InitStructure.Mode  =  GPIO_MODE_OUTPUT_OD;  
//  /*设置引脚为上拉模式*/
//  GPIO_InitStructure.Pull  =  GPIO_NOPULL;
//  /*设置引脚速率为高速 */   
//  GPIO_InitStructure.Speed = GPIO_SPEED_HIGH; 
//  /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
//  HAL_GPIO_Init(GTP_I2C_SCL_GPIO_PORT, &GPIO_InitStructure);	
//   /*选择要控制的GPIO引脚*/															   
//  GPIO_InitStructure.Pin =GTP_I2C_SDA_PIN;	
//   /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
//  HAL_GPIO_Init(GTP_I2C_SDA_GPIO_PORT, &GPIO_InitStructure);
//  /*选择要控制的GPIO引脚*/															   
//  GPIO_InitStructure.Pin = GTP_RST_GPIO_PIN;	
//  /*设置引脚的输出类型为输入*/
//  GPIO_InitStructure.Mode  =  GPIO_MODE_OUTPUT_PP;  
//  /*设置引脚为上拉模式*/
//  GPIO_InitStructure.Pull  =  GPIO_PULLDOWN;
//  /*设置引脚速率为高速 */   
//  GPIO_InitStructure.Speed = GPIO_SPEED_HIGH; 
//  /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
//  HAL_GPIO_Init(GTP_RST_GPIO_PORT, &GPIO_InitStructure);	
//  /*选择要控制的GPIO引脚*/															   
//  GPIO_InitStructure.Pin = GTP_RST_GPIO_PIN;	
//   /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
//  HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);	
//}


/**
  * @brief  对GT91xx芯片进行复位
  * @param  无
  * @retval 无
  */
void I2C_ResetChip(void)
{
  GPIO_InitTypeDef GPIO_InitStructure;
  /*选择要控制的GPIO引脚*/															   
  GPIO_InitStructure.Pin =GTP_INT_GPIO_PIN;	
  /*设置引脚的输出类型为输入*/
  GPIO_InitStructure.Mode  =  GPIO_MODE_OUTPUT_PP;  
  /*设置引脚为上拉模式*/
  GPIO_InitStructure.Pull  =  GPIO_PULLDOWN;
  /*设置引脚速率为高速 */   
  GPIO_InitStructure.Speed = GPIO_SPEED_HIGH; 
  /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
  HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);	
  /*复位为低电平，为初始化做准备*/
  digitalLow (GTP_RST_GPIO_PORT,GTP_RST_GPIO_PIN);
  Delay(0x0FFFFF);
  /*拉高一段时间，进行初始化*/
  digitalHigh (GTP_RST_GPIO_PORT,GTP_RST_GPIO_PIN);
  Delay(0x0FFFFF);
  /*选择要控制的GPIO引脚*/															   
  GPIO_InitStructure.Pin =GTP_INT_GPIO_PIN;	
  /*设置引脚的输出类型为输入*/
  GPIO_InitStructure.Mode  =  GPIO_MODE_INPUT;  
  /*设置引脚为上拉模式*/
  GPIO_InitStructure.Pull  =  GPIO_NOPULL;
  /*设置引脚速率为高速 */   
  GPIO_InitStructure.Speed = GPIO_SPEED_HIGH; 
  /*调用库函数，使用上面配置的GPIO_InitStructure初始化GPIO*/
  HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);	
}

/**
  * @brief  I2C 外设(GT5xx)初始化
  * @param  无
  * @retval 无
  */
void I2C_Touch_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 1. 开启时钟 */
    __HAL_RCC_GPIOD_CLK_ENABLE(); // SCL, SDA, RST
    __HAL_RCC_GPIOG_CLK_ENABLE(); // INT

    /* 2. 配置 SCL (PD7) 和 SDA (PD3) 为开漏输出 (模拟I2C标准) */
    GPIO_InitStructure.Pin = GTP_I2C_SCL_PIN | GTP_I2C_SDA_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_OD; // 开漏输出
    GPIO_InitStructure.Pull = GPIO_PULLUP;         // 必须外部或内部上拉
    GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_MEDIUM; // 降低频率减少干扰
    HAL_GPIO_Init(GTP_I2C_SCL_GPIO_PORT, &GPIO_InitStructure);

    /* 3. 配置 RST (PD6) 为推挽输出 */
    GPIO_InitStructure.Pin = GTP_RST_GPIO_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GTP_RST_GPIO_PORT, &GPIO_InitStructure);

    /* 4. 配置 INT (PG8) 为推挽输出 (用于握手选择0xBA地址) */
    GPIO_InitStructure.Pin = GTP_INT_GPIO_PIN;
    HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);

    /* 5. 严格的复位时序 (选择 0xBA 地址) */
    HAL_GPIO_WritePin(GTP_INT_GPIO_PORT, GTP_INT_GPIO_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GTP_RST_GPIO_PORT, GTP_RST_GPIO_PIN, GPIO_PIN_RESET);
    HAL_Delay(20); // 必须大于 10ms

    HAL_GPIO_WritePin(GTP_RST_GPIO_PORT, GTP_RST_GPIO_PIN, GPIO_PIN_SET);
    HAL_Delay(50); // 等待芯片稳定

    /* 6. 将 INT 引脚切换为浮空输入，准备接收数据 */
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GTP_INT_GPIO_PORT, &GPIO_InitStructure);
}
/*
*********************************************************************************************************
*	函 数 名: i2c_Delay
*	功能说明: I2C总线位延迟，最快400KHz
*	形    参：无
*	返 回 值: 无
*********************************************************************************************************
*/
static void i2c_Delay(void)
{
    // 将 300 改小，STM32F4 跑 168Mhz 时，大概 50~100 就能满足 400KHz 左右的时序
    volatile uint32_t i; 
    for (i = 0; i < 50; i++); 
}
/*
*********************************************************************************************************
*	函 数 名: i2c_Start
*	功能说明: CPU发起I2C总线启动信号
*	形    参：无
*	返 回 值: 无
*********************************************************************************************************
*/
void i2c_Start(void)
{
	/* 当SCL高电平时，SDA出现一个下跳沿表示I2C总线启动信号 */
	I2C_SDA_1();
	I2C_SCL_1();
	i2c_Delay();
	I2C_SDA_0();
	i2c_Delay();
	I2C_SCL_0();
	i2c_Delay();
}

/*
*********************************************************************************************************
*	函 数 名: i2c_Start
*	功能说明: CPU发起I2C总线停止信号
*	形    参：无
*	返 回 值: 无
*********************************************************************************************************
*/
void i2c_Stop(void)
{
	/* 当SCL高电平时，SDA出现一个上跳沿表示I2C总线停止信号 */
	I2C_SDA_0();
	I2C_SCL_1();
	i2c_Delay();
	I2C_SDA_1();
}

/*
*********************************************************************************************************
*	函 数 名: i2c_SendByte
*	功能说明: CPU向I2C总线设备发送8bit数据
*	形    参：_ucByte ： 等待发送的字节
*	返 回 值: 无
*********************************************************************************************************
*/
void i2c_SendByte(uint8_t _ucByte)
{
	uint8_t i;

	/* 先发送字节的高位bit7 */
	for (i = 0; i < 8; i++)
	{		
		if (_ucByte & 0x80)
		{
			I2C_SDA_1();
		}
		else
		{
			I2C_SDA_0();
		}
		i2c_Delay();
		I2C_SCL_1();
		i2c_Delay();	
		I2C_SCL_0();
		if (i == 7)
		{
			 I2C_SDA_1(); // 释放总线
		}
		_ucByte <<= 1;	/* 左移一个bit */
		i2c_Delay();
	}
}

/*
*********************************************************************************************************
*	函 数 名: i2c_ReadByte
*	功能说明: CPU从I2C总线设备读取8bit数据
*	形    参：无
*	返 回 值: 读到的数据
*********************************************************************************************************
*/
uint8_t i2c_ReadByte(void)
{
	uint8_t i;
	uint8_t value;

	/* 读到第1个bit为数据的bit7 */
	value = 0;
	for (i = 0; i < 8; i++)
	{
		value <<= 1;
		I2C_SCL_1();
		i2c_Delay();
		if (I2C_SDA_READ())
		{
			value++;
		}
		I2C_SCL_0();
		i2c_Delay();
	}
	return value;
}

/*
*********************************************************************************************************
*	函 数 名: i2c_WaitAck
*	功能说明: CPU产生一个时钟，并读取器件的ACK应答信号
*	形    参：无
*	返 回 值: 返回0表示正确应答，1表示无器件响应
*********************************************************************************************************
*/
uint8_t i2c_WaitAck(void)
{
	uint8_t re;

	I2C_SDA_1();	/* CPU释放SDA总线 */
	i2c_Delay();
	I2C_SCL_1();	/* CPU驱动SCL = 1, 此时器件会返回ACK应答 */
	i2c_Delay();
	if (I2C_SDA_READ())	/* CPU读取SDA口线状态 */
	{
		re = 1;
	}
	else
	{
		re = 0;
	}
	I2C_SCL_0();
	i2c_Delay();
	return re;
}

/*
*********************************************************************************************************
*	函 数 名: i2c_Ack
*	功能说明: CPU产生一个ACK信号
*	形    参：无
*	返 回 值: 无
*********************************************************************************************************
*/
void i2c_Ack(void)
{
	I2C_SDA_0();	/* CPU驱动SDA = 0 */
	i2c_Delay();
	I2C_SCL_1();	/* CPU产生1个时钟 */
	i2c_Delay();
	I2C_SCL_0();
	i2c_Delay();
	I2C_SDA_1();	/* CPU释放SDA总线 */
}

/*
*********************************************************************************************************
*	函 数 名: i2c_NAck
*	功能说明: CPU产生1个NACK信号
*	形    参：无
*	返 回 值: 无
*********************************************************************************************************
*/
void i2c_NAck(void)
{
	I2C_SDA_1();	/* CPU驱动SDA = 1 */
	i2c_Delay();
	I2C_SCL_1();	/* CPU产生1个时钟 */
	i2c_Delay();
	I2C_SCL_0();
	i2c_Delay();	
}



#define I2C_DIR_WR	0		/* 写控制bit */
#define I2C_DIR_RD	1		/* 读控制bit */
/**
  * @brief   使用IIC读取数据
  * @param   
  * 	@arg ClientAddr:从设备地址
  *		@arg pBuffer:存放由从机读取的数据的缓冲区指针
  *		@arg NumByteToRead:读取的数据长度
  * @retval  无
  */
uint32_t I2C_ReadBytes(uint8_t ClientAddr, uint8_t* pBuffer, uint16_t NumByteToRead)
{
    i2c_Start();
    i2c_SendByte(ClientAddr | I2C_DIR_RD);
    if (i2c_WaitAck() != 0) goto cmd_fail;

    while(NumByteToRead) 
    {
        *pBuffer = i2c_ReadByte();
        
        // 每读完一个字节，强制延时，确保总线电平释放稳准
        i2c_Delay(); 

        pBuffer++; 
        NumByteToRead--;
        
        if(NumByteToRead == 0)
            i2c_NAck();
        else
            i2c_Ack();
    }
    i2c_Stop();
    return 0;

cmd_fail:
    i2c_Stop();
    return 1;
}
/**
  * @brief   使用IIC写入数据
  * @param   
  * 	@arg ClientAddr:从设备地址
  *		@arg pBuffer:缓冲区指针
  *     @arg NumByteToWrite:写的字节数
  * @retval  无
  */
uint32_t I2C_WriteBytes(uint8_t ClientAddr, uint8_t* pBuffer, uint8_t NumByteToWrite)
{
    uint16_t m;	
    i2c_Stop();
    for (m = 0; m < 1000; m++)
    {				
        i2c_Start();
        i2c_SendByte(ClientAddr | I2C_DIR_WR);
        if (i2c_WaitAck() == 0) break;
    }
    if (m == 1000) return 1;

    while(NumByteToWrite--)
    {
        i2c_SendByte(*pBuffer);
        if (i2c_WaitAck() != 0) return 1;
        pBuffer++;
        i2c_Delay(); // 字节间微秒延时
    }
    i2c_Stop();
    HAL_Delay(20); // 给芯片充足时间把 186 字节写入 EEPROM
    return 0;
}

/*********************************************END OF FILE**********************/
