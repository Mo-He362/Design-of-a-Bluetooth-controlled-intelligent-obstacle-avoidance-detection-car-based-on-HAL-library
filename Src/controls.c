/**
  ******************************************************************************
  * @file    controls.c
  * @brief   遥控器状态机 + 控制帧打包
  *
  * 【逻辑】
  *   总开关键  : 开 / 关 之间切换（上电默认关闭，安全）
  *   模式键    : 手动 / 自动 之间切换（自动 = ctrl.bit1 = 1）
  *   前进/后退 : 按住时把 fwd 覆盖成 ±127，同时置 ctrl.bit2 / bit3
  *   摇杆下压  : 只在手动模式下有效，切换"数据来源"：摇杆 ↔ 陀螺仪
  *
  * 【数据来源】
  *   摇杆模式  : fwd = -摇杆Y（前推 → 正），turn = 摇杆X
  *   陀螺仪模式: fwd = -roll 换算（前抬 → 后退），turn = +pitch 换算（右倾 → 右转）
  ******************************************************************************
  */

#include "controls.h"
#include "buttons.h"

/* 摇杆死区：绝对值小于它就算 0，避免手松开时车还在慢慢动 */
#define CTRL_JOY_DEADZONE     5

/* 陀螺仪模式：倾斜多少度算"满速" */
#define CTRL_ANGLE_FULL_DEG   30.0f

/* int8 的对称最大幅值（-127 ~ +127，避开 -128 这种不对称值） */
#define CTRL_I8_MAX           127
#define CTRL_I8_MIN           (-127)

/* ---------------------------- 小工具 -------------------------------------- */

/* 把任意整数夹到 int8 的安全范围 */
static int8_t clamp_i8(int32_t v)
{
  if (v > CTRL_I8_MAX)
  {
    return (int8_t)CTRL_I8_MAX;
  }
  if (v < CTRL_I8_MIN)
  {
    return (int8_t)CTRL_I8_MIN;
  }
  return (int8_t)v;
}

/* 摇杆死区处理 */
static int16_t apply_deadzone(int16_t v)
{
  if ((v > -CTRL_JOY_DEADZONE) && (v < CTRL_JOY_DEADZONE))
  {
    return 0;
  }
  return v;
}

/* -------------------------------- API ------------------------------------- */

void Controls_Init(ControlState *st)
{
  if (st == NULL)
  {
    return;
  }

  st->power = 0U;                      /* 上电默认关闭：车不会自己跑 */
  st->auto_mode = 0U;                  /* 默认手动模式（bit1 = 0，解析端会执行） */
  st->source = (uint8_t)CTRL_SOURCE_JOYSTICK;
  st->ctrl = 0U;
  st->fwd = 0;
  st->turn = 0;
}

ControlEvent Controls_Update(ControlState *st, const Attitude *att,
                             uint8_t gyro_ok,
                             int16_t joy_x, int16_t joy_y)
{
  ControlEvent evt = CTRL_EVT_NONE;
  int16_t fwd = 0;
  int16_t turn = 0;

  if ((st == NULL) || (att == NULL))
  {
    return CTRL_EVT_NONE;
  }

  /* ---------- 1) 按键事件：只改"状态"，具体值在下面算 ---------- */

  /* 总开关：开 ↔ 关 */
  if (Buttons_JustPressed(BTN_POWER) != 0U)
  {
    st->power = (st->power != 0U) ? 0U : 1U;
    evt = (st->power != 0U) ? CTRL_EVT_POWER_ON : CTRL_EVT_POWER_OFF;
  }

  /* 模式：手动 ↔ 自动 */
  if (Buttons_JustPressed(BTN_MODE) != 0U)
  {
    st->auto_mode = (st->auto_mode != 0U) ? 0U : 1U;
    evt = (st->auto_mode != 0U) ? CTRL_EVT_MODE_AUTO : CTRL_EVT_MODE_MANUAL;
  }

  /* 摇杆下压：手动模式下切换数据源（自动模式下按了没反应） */
  if ((Buttons_JustPressed(BTN_JOY_SW) != 0U) && (st->auto_mode == 0U))
  {
    st->source = (st->source == (uint8_t)CTRL_SOURCE_JOYSTICK)
                 ? (uint8_t)CTRL_SOURCE_GYRO
                 : (uint8_t)CTRL_SOURCE_JOYSTICK;
    evt = (st->source == (uint8_t)CTRL_SOURCE_JOYSTICK)
          ? CTRL_EVT_SRC_JOYSTICK : CTRL_EVT_SRC_GYRO;
  }

  /* ---------- 2) 按数据源计算 fwd / turn ---------- */
  if (st->source == (uint8_t)CTRL_SOURCE_JOYSTICK)
  {
    /* 摇杆往前推 → joy_y 变负 → fwd 为正（前进） */
    fwd = (int16_t)(-apply_deadzone(joy_y));
    turn = apply_deadzone(joy_x);
  }
  else
  {
    if (gyro_ok == 0U)
    {
      /* 陀螺仪掉线：宁可不发指令，也不要用"上一次的角度"继续开车 */
      fwd = 0;
      turn = 0;
    }
    else
    {
      /* 陀螺仪：roll 正 = 前端抬起 → 后退；pitch 正 = 右侧下沉 → 右转。
         30° 对应满速（127），再大就限幅。 */
      fwd = (int16_t)(-(att->angle_roll_deg) *
                      ((float)CTRL_I8_MAX / CTRL_ANGLE_FULL_DEG));
      turn = (int16_t)((att->angle_pitch_deg) *
                       ((float)CTRL_I8_MAX / CTRL_ANGLE_FULL_DEG));
    }
  }

  /* ---------- 3) 前进/后退按键：按住时覆盖前进量 ---------- */
  if ((Buttons_IsDown(BTN_FWD) != 0U) && (Buttons_IsDown(BTN_BWD) == 0U))
  {
    fwd = CTRL_I8_MAX;
  }
  else if ((Buttons_IsDown(BTN_BWD) != 0U) && (Buttons_IsDown(BTN_FWD) == 0U))
  {
    fwd = CTRL_I8_MIN;
  }
  else if ((Buttons_IsDown(BTN_FWD) != 0U) && (Buttons_IsDown(BTN_BWD) != 0U))
  {
    fwd = 0;    /* 两个一起按 = 停车，避免"想停却冲出去" */
  }
  else
  {
    /* 没按，保持数据源算出来的值 */
  }

  /* ---------- 4) 打包控制字节 ---------- */
  st->ctrl = 0U;
  if (st->power != 0U)
  {
    st->ctrl |= CTRL_BIT_POWER;
  }
  if (st->auto_mode != 0U)
  {
    st->ctrl |= CTRL_BIT_AUTO;
  }
  if (Buttons_IsDown(BTN_FWD) != 0U)
  {
    st->ctrl |= CTRL_BIT_FWD_PULSE;
  }
  if (Buttons_IsDown(BTN_BWD) != 0U)
  {
    st->ctrl |= CTRL_BIT_BWD_PULSE;
  }

  /* ---------- 5) 关总开关或自动模式：不发手动指令 ---------- */
  if ((st->power == 0U) || (st->auto_mode != 0U))
  {
    fwd = 0;
    turn = 0;
  }

  st->fwd = clamp_i8((int32_t)fwd);
  st->turn = clamp_i8((int32_t)turn);

  return evt;
}

void Controls_BuildFrame(const ControlState *st,
                         uint8_t frame[CONTROLS_FRAME_LEN])
{
  if ((st == NULL) || (frame == NULL))
  {
    return;
  }

  frame[0] = CONTROLS_FRAME_HEAD;              /* 0xA5 */
  frame[1] = st->ctrl;                         /* 控制位 */
  frame[2] = (uint8_t)st->fwd;                 /* int8 的位模式 */
  frame[3] = (uint8_t)st->turn;
  /* 校验和：三个字节相加，自然溢出到 8 位，正好等于 & 0xFF */
  frame[4] = (uint8_t)(frame[1] + frame[2] + frame[3]);
  frame[5] = CONTROLS_FRAME_TAIL;              /* 0x5A */
}
