/**
  ******************************************************************************
  * @file    buttons.h
  * @brief   5 个按键的读取与消抖
  *
  * 【接线】全部是"按键另一端接 GND、单片机内部上拉"的接法：
  *   按下 = 低电平（0），松开 = 高电平（1）。
  *
  *   PA2 -> 总开关按键
  *   PA3 -> 模式切换按键（自动 / 手动）
  *   PA4 -> 前进按键
  *   PA5 -> 后退按键
  *   PA6 -> 摇杆模块的下压按键（SW）
  *
  * 【消抖】机械按键按下/松开时会有几毫秒的抖动，
  *   这里每 10ms 采样一次，连续 3 次（30ms）都一样才认账。
  ******************************************************************************
  */

#ifndef __BUTTONS_H
#define __BUTTONS_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>

/* 按键编号：顺序和 main.h 里的引脚一一对应 */
typedef enum
{
  BTN_POWER = 0,   /* 总开关 */
  BTN_MODE,        /* 模式切换：自动 / 手动 */
  BTN_FWD,         /* 前进 */
  BTN_BWD,         /* 后退 */
  BTN_JOY_SW,      /* 摇杆下压（手动模式下切换数据源） */
  BTN_COUNT
} ButtonId;

/** @brief 配置 5 个按键引脚（输入 + 内部上拉），并清空状态 */
void Buttons_Init(void);

/** @brief 每 10ms 调用一次：采样 + 消抖 + 产生"刚按下"事件 */
void Buttons_Update(void);

/** @brief 当前是否按住（已消抖）：1 = 按住 */
uint8_t Buttons_IsDown(ButtonId id);

/** @brief 本次 Update 是否检测到"从松开变成按下"：1 = 刚按下（只保持一个周期） */
uint8_t Buttons_JustPressed(ButtonId id);

#ifdef __cplusplus
}
#endif

#endif /* __BUTTONS_H */
