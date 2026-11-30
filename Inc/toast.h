/**
  ******************************************************************************
  * @file    toast.h
  * @brief   屏幕中央的"悬浮窗"：系统状态改变时显示 1 秒
  *
  * 【样子】
  *   ┌──────────────────────────┐
  *   │          MODE            │   ← 标题（居中）
  *   │                          │
  *   │          AUTO            │   ← 内容（居中）
  *   └──────────────────────────┘
  *
  * 【用法】
  *   状态改变时调用 Toast_Show("MODE", "AUTO")；
  *   主循环每 10ms 调用 Toast_Tick()，到时间它会自己擦掉并返回 1，
  *   调用者收到 1 之后要把两个小球重新画一遍（因为弹窗遮挡过）。
  ******************************************************************************
  */

#ifndef __TOAST_H
#define __TOAST_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/** @brief 初始化（不做任何绘制） */
void Toast_Init(void);

/**
  * @brief 在屏幕正中央弹出一个两行窗口，1 秒后自动消失
  * @param title 第一行（如 "POWER"）
  * @param value 第二行（如 "ON"）
  */
void Toast_Show(const char *title, const char *value);

/** @brief 当前有没有弹窗 */
uint8_t Toast_IsActive(void);

/**
  * @brief 主循环每 10ms 调用一次
  * @retval 1 = 弹窗刚刚消失（调用者需要重画小球），0 = 没消失或本来就没有
  */
uint8_t Toast_Tick(void);

/** @brief 直接取消（不擦除画面），用于切到故障页等会整屏重画的情况 */
void Toast_Cancel(void);

#ifdef __cplusplus
}
#endif

#endif /* __TOAST_H */
