/**
 * @file lv_port_disp.c
 *
 */

/*Copy this file as "lv_port_disp.c" and set this value to "1" to enable content*/
#if 1

/*********************
 * INCLUDES
 *********************/
 #include "lvgl.h"
#include "lv_port_disp.h"
#include <stdbool.h>
#include "bsp_ili9806g_lcd.h"


/*********************
 * DEFINES
 *********************/
// 设置屏幕分辨率
#ifndef MY_DISP_HOR_RES
    #define MY_DISP_HOR_RES    480
#endif

#ifndef MY_DISP_VER_RES
    #define MY_DISP_VER_RES    800
#endif

/**********************
 * TYPEDEFS
 **********************/

/**********************
 * STATIC PROTOTYPES
 **********************/
static void disp_init(void);

static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p);

/**********************
 * STATIC VARIABLES
 **********************/

/**********************
 * MACROS
 **********************/

/**********************
 * GLOBAL FUNCTIONS
 **********************/

void lv_port_disp_init(void)
{
    /*-------------------------
     * Initialize your display
     * -----------------------*/
    disp_init();

    /*-----------------------------
     * Create a buffer for drawing
     *----------------------------*/

    /* 使用 Example 1: 单缓冲区 (最节省内存，由于你有 FSMC 速度也很快) */
    static lv_disp_draw_buf_t draw_buf_dsc_1;
    
    // 定义缓冲区大小：这里设为 40行 (480 * 40 * 2字节 ≈ 38KB)
    static lv_color_t buf_1[MY_DISP_HOR_RES * 15]; 
    
    // 初始化显示缓冲区
    lv_disp_draw_buf_init(&draw_buf_dsc_1, buf_1, NULL, MY_DISP_HOR_RES * 15);   

    /*-----------------------------------
     * Register the display in LVGL
     *----------------------------------*/

    static lv_disp_drv_t disp_drv;                         /*Descriptor of a display driver*/
    lv_disp_drv_init(&disp_drv);                    /*Basic initialization*/

    /*Set up the functions to access to your display*/

    /*Set the resolution of the display*/
    disp_drv.hor_res = MY_DISP_HOR_RES;
    disp_drv.ver_res = MY_DISP_VER_RES;

    /*Used to copy the buffer's content to the display*/
    disp_drv.flush_cb = disp_flush;

    /*Set a display buffer*/
    disp_drv.draw_buf = &draw_buf_dsc_1;

    /*Finally register the driver*/
    lv_disp_drv_register(&disp_drv);
}

/**********************
 * STATIC FUNCTIONS
 **********************/

/*Initialize your display and the required peripherals.*/
static void disp_init(void)
{
    /* 你的屏幕初始化已经在 main.c 或 freertos.c 里调用过 ILI9806G_Init() 了
       所以这里可以留空，或者为了保险再调用一次也可以 */
}

/*Flush the content of the internal buffer the specific area on the display
 *You can use DMA or any hardware acceleration to do this operation in the background but
 *'lv_disp_flush_ready()' has to be called when finished.*/
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    // 1. 计算要刷新的区域宽高
    uint16_t width = area->x2 - area->x1 + 1;
    uint16_t height = area->y2 - area->y1 + 1;

    // 2. 利用你的驱动开辟窗口
    ILI9806G_OpenWindow(area->x1, area->y1, width, height);

    // 3. 发送写内存命令 (0x2C 是通用的写GRAM命令，通常封装在 SetPixel 或 Write_Cmd 里)
    // 根据你的驱动 bsp_ili9806g_lcd.c，这里应该是 CMD_SetPixel (通常定义为 0x2C)
    ILI9806G_Write_Cmd(CMD_SetPixel); 

    // 4. 循环发送颜色数据
    // 注意：LVGL 的 color_p->full 本身就是 16位 (RGB565) 数据
    for(int i = 0; i < width * height; i++)
    {
        ILI9806G_Write_Data(color_p->full);
        color_p++;
    }

    /*IMPORTANT!!!
     *Inform the graphics library that you are ready with the flushing*/
    lv_disp_flush_ready(disp_drv);
}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif

