/**
  ******************************************************************************
  * @file    ssd1306.h
  * @brief   SSD1306 128x64 OLED 驱动（I2C，自带 1KB 显存）
  *
  * 【用法思路】
  *   所有绘图都先画在内存里的 1KB 显存上，画完调用一次 SSD1306_UpdateScreen()
  *   再整体推给屏幕。这样屏幕上不会出现"画到一半"的撕裂或闪烁。
  *
  * 【坐标系】
  *   x：0~127，从左到右，单位是像素
  *   page：0~7，从上到下，单位是"页"（一页 8 像素高，正好放一行 6x8 小字）
  *   所以一个字符的位置就是 (x, page)，一行最多放 21 个字符（21×6=126 像素）
  ******************************************************************************
  */

#ifndef __SSD1306_H
#define __SSD1306_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>

/* ============================== 屏幕尺寸 ================================== */
#define SSD1306_WIDTH            128U                        /* 宽 128 像素 */
#define SSD1306_HEIGHT           64U                         /* 高 64 像素 */
#define SSD1306_PAGE_COUNT       (SSD1306_HEIGHT / 8U)       /* 64/8 = 8 页 */
#define SSD1306_COLUMN_COUNT     SSD1306_WIDTH               /* 列数 = 宽度 */

/* ============================== 返回状态 ================================== */
typedef enum
{
  SSD1306_OK          = 0U,   /* 成功 */
  SSD1306_ERROR_I2C   = 1U,   /* 传输失败：NACK 或超时 */
  SSD1306_ERROR_ABSENT= 2U    /* 这个地址根本没人应答（屏幕没接/地址不对） */
} SSD1306_Status;

/* ============================== 对外函数 ================================== */

/**
  * @brief  初始化屏幕（敲门 → 发初始化命令 → 清屏）
  * @param  hi2c  已初始化的 I2C 句柄
  * @param  addr7 7 位地址（0x3C 最常见，少数是 0x3D）
  * @retval SSD1306_OK 表示成功
  */
SSD1306_Status SSD1306_Init(I2C_HandleTypeDef *hi2c, uint16_t addr7);

/** @brief 返回当前使用的 7 位地址（调试用） */
uint16_t SSD1306_GetAddress(void);

/** @brief 返回最后一次错误（main.c 用它判断屏幕是否还在线） */
uint8_t SSD1306_GetLastError(void);

/** @brief 把整块显存填成同一种颜色：color=0 全黑，color 非 0 全白 */
void SSD1306_Fill(uint8_t color);

/** @brief 清屏（等于 SSD1306_Fill(0)） */
void SSD1306_Clear(void);

/**
  * @brief  把 1KB 显存整块推给屏幕（8 页 × 128 字节，约 23ms @400kHz）
  * @note   阻塞式，每页一次 I2C 传输
  */
void SSD1306_UpdateScreen(void);

/**
  * @brief  移动文字光标
  * @param  x    0~127，像素列
  * @param  page 0~7，文字行（每行 8 像素高）
  */
void SSD1306_SetCursor(uint8_t x, uint8_t page);

/**
  * @brief  在光标处画一个字符（白字黑底）
  * @param  ch 可打印 ASCII（0x20~0x5F）；小写会自动当大写画，其它画成 '?'
  */
void SSD1306_DrawChar(char ch);

/** @brief 在光标处画一个反白字符（黑字白底，用于标题栏） */
void SSD1306_DrawCharInverse(char ch);

/** @brief 从光标处画一串字符，每画一个光标右移 6 像素 */
void SSD1306_WriteString(const char *str);

/** @brief 从光标处画一串反白字符 */
void SSD1306_WriteStringInverse(const char *str);

/** @brief 定位后画一串普通字符（最常用） */
void SSD1306_WriteStringAt(uint8_t x, uint8_t page, const char *str);

/** @brief 定位后画一串反白字符 */
void SSD1306_WriteStringAtInverse(uint8_t x, uint8_t page, const char *str);

/* ----------------------- 画点 / 画圆 / 局部刷屏 --------------------------- */

/**
  * @brief  点亮或熄灭一个像素（只改内存里的显存，不动屏幕）
  * @param  x 0~127；y 0~63；color 0 = 黑，非 0 = 白
  * @note   越界会被忽略，所以算出来可能越界的点也可以放心交给它
  */
void SSD1306_DrawPixel(uint8_t x, uint8_t y, uint8_t color);

/** @brief 把一块矩形区域在显存里清成黑色（只改显存，不动屏幕） */
void SSD1306_ClearArea(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);

/**
  * @brief  画一个空心矩形边框（1 像素宽）
  * @param  color 0 = 黑边框，非 0 = 白边框
  */
void SSD1306_DrawRect(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t color);

/**
  * @brief  画一个实心圆（小球），坐标为圆心像素
  * @note   只改显存；画完要自己调用 SSD1306_UpdateArea() 才会显示出来
  */
void SSD1306_DrawCircleFilled(int16_t cx, int16_t cy, int16_t radius);

/**
  * @brief  只把一块矩形区域推给屏幕（局部刷新）
  * @param  x0,y0 左上角像素坐标；x1,y1 右下角像素坐标（含）
  * @note   比 SSD1306_UpdateScreen() 快得多：小球只占十几个像素宽，
  *         每帧只发几十字节，所以能跑到几十帧每秒而不占满 I2C 总线
  */
void SSD1306_UpdateArea(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);

#ifdef __cplusplus
}
#endif

#endif /* __SSD1306_H */
