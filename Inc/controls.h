/**
  ******************************************************************************
  * @file    controls.h
  * @brief   遥控器状态机：总开关 / 自动手动 / 数据源 / 前进后退按键
  *          并把结果打包成解析端要求的 6 字节控制帧
  *
  * 【控制帧格式】（与解析端 uart_handler_control() 完全一致）
  *   ┌──────┬───────┬─────────┬────────┬──────────┬──────┐
  *   │ 0xA5 │ ctrl  │  fwd    │  turn  │ checksum │ 0x5A │
  *   └──────┴───────┴─────────┴────────┴──────────┴──────┘
  *    帧头   控制位   int8      int8     (ctrl+fwd+turn)&0xFF   帧尾
  *
  * 【控制字节 ctrl 的位】
  *   bit0 = 总开关（1 = 开）
  *   bit1 = 模式（0 = 手动，1 = 自动）——解析端只在 !control_mode 时执行
  *   bit2 = 前进脉冲（按住前进键）
  *   bit3 = 后退脉冲（按住后退键）
  ******************************************************************************
  */

#ifndef __CONTROLS_H
#define __CONTROLS_H

#ifdef __cplusplus
extern "C" {
#endif

#include "attitude.h"
#include <stdint.h>

/* 帧长与帧头帧尾 */
#define CONTROLS_FRAME_LEN      6U
#define CONTROLS_FRAME_HEAD     0xA5U
#define CONTROLS_FRAME_TAIL     0x5AU

/* 控制字节的位 */
#define CTRL_BIT_POWER          0x01U
#define CTRL_BIT_AUTO           0x02U
#define CTRL_BIT_FWD_PULSE      0x04U
#define CTRL_BIT_BWD_PULSE      0x08U

/* 数据来源：摇杆 或 陀螺仪 */
typedef enum
{
  CTRL_SOURCE_JOYSTICK = 0,
  CTRL_SOURCE_GYRO
} ControlSource;

/* 状态变化事件（用来决定弹窗显示什么） */
typedef enum
{
  CTRL_EVT_NONE = 0,
  CTRL_EVT_POWER_ON,
  CTRL_EVT_POWER_OFF,
  CTRL_EVT_MODE_AUTO,
  CTRL_EVT_MODE_MANUAL,
  CTRL_EVT_SRC_JOYSTICK,
  CTRL_EVT_SRC_GYRO
} ControlEvent;

/* 遥控器的完整状态 */
typedef struct
{
  uint8_t power;        /* 1 = 总开关打开 */
  uint8_t auto_mode;    /* 1 = 自动模式，0 = 手动模式 */
  uint8_t source;       /* ControlSource */
  uint8_t ctrl;         /* 打包好的控制字节 */
  int8_t  fwd;          /* 实际发送的前后值（-127 ~ 127） */
  int8_t  turn;         /* 实际发送的左右值（-127 ~ 127） */
} ControlState;

/** @brief 上电默认：总开关关闭、手动模式、摇杆数据源 */
void Controls_Init(ControlState *st);

/**
  * @brief 每 10ms 调用一次：处理按键、计算 fwd/turn、更新控制字节
  * @param att        互补滤波后的姿态（陀螺仪模式用）
  * @param gyro_ok    1 = 陀螺仪在线；陀螺仪模式下离线时强制发 0，防止车"带着旧数据跑"
  * @param joy_x      摇杆 X（-127 ~ 128）
  * @param joy_y      摇杆 Y（-127 ~ 128）
  * @retval 本次发生的状态变化（没有变化返回 CTRL_EVT_NONE）
  */
ControlEvent Controls_Update(ControlState *st, const Attitude *att,
                             uint8_t gyro_ok,
                             int16_t joy_x, int16_t joy_y);

/** @brief 按帧格式打包（含校验和与帧尾） */
void Controls_BuildFrame(const ControlState *st,
                         uint8_t frame[CONTROLS_FRAME_LEN]);

#ifdef __cplusplus
}
#endif

#endif /* __CONTROLS_H */
