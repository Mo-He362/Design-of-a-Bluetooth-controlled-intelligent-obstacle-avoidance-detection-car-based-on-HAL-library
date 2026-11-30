/**
  ******************************************************************************
  * @file    attitude.c
  * @brief   互补滤波姿态解算（加速度计 + 陀螺仪）
  *
  * 【数据流】
  *   原始数据 ──► 加速度计算角度（抖但长期准） ─┐
  *                                              ├─► 加权融合 ─► 稳定的角度
  *   原始数据 ──► 陀螺仪角速度 × dt 积分 ──────┘     α : (1-α)
  *
  * 【公式推导（一句话版）】
  *   陀螺仪积分"信得过一阵子"，加速度计"信得过长期"，
  *   所以每一步：新角度 = 98% 的陀螺仪预测 + 2% 的加速度计测量。
  ******************************************************************************
  */

#include "attitude.h"
#include <math.h>

/* 弧度 → 角度 的换算系数：180 / π */
#define RAD_TO_DEG      57.29577951f

/* ------------------------------ 小工具 ------------------------------------ */

/* 把 v 限制在 [lo, hi] 之间 */
static float clamp_float(float v, float lo, float hi)
{
  if (v < lo)
  {
    return lo;
  }
  if (v > hi)
  {
    return hi;
  }
  return v;
}

/* -------------------------------- API ------------------------------------- */

void Attitude_Reset(Attitude *att)
{
  if (att == NULL)
  {
    return;
  }

  att->angle_roll_deg = 0.0f;
  att->angle_pitch_deg = 0.0f;
  att->initialized = 0U;    /* 0 表示"下次采样请用加速度计做初值" */
}

void Attitude_Update(Attitude *att, const MPU6050_Raw *raw, float dt_s)
{
  float ax, ay, az;
  float acc_roll, acc_pitch;
  float gyro_roll_rate, gyro_pitch_rate;

  if ((att == NULL) || (raw == NULL))
  {
    return;
  }

  /* 把 int16 原始值转成浮点，后面全用浮点算 */
  ax = (float)raw->accel_x;
  ay = (float)raw->accel_y;
  az = (float)raw->accel_z;

  /* ---- 第一步：用加速度计算角度（重力方向反推姿态） ----
     roll  = atan2(ay, az)
     pitch = atan2(-ax, sqrt(ay² + az²))
     这两个就是 MPU6050 教程里的标准公式。 */
  acc_roll  = atan2f(ay, az) * RAD_TO_DEG;
  acc_pitch = atan2f(-ax, sqrtf((ay * ay) + (az * az))) * RAD_TO_DEG;

  /* ---- 第二步：把陀螺仪的原始值换算成角速度（度/秒） ---- */
  gyro_roll_rate  = (float)raw->gyro_x / ATTITUDE_GYRO_LSB_PER_DPS;
  gyro_pitch_rate = (float)raw->gyro_y / ATTITUDE_GYRO_LSB_PER_DPS;

  /* ---- 第三步：互补滤波 ----
     第一次采样时没有历史值，直接用加速度计角度当初值，
     这样上电瞬间角度就是对的，不会从 0 慢慢爬过去。 */
  if (att->initialized == 0U)
  {
    att->angle_roll_deg = acc_roll;
    att->angle_pitch_deg = acc_pitch;
    att->initialized = 1U;
    return;
  }

  /* 核心一行：98% 的（上次角度 + 陀螺积分） + 2% 的加速度计角度。
     陀螺负责"快"，加速度计负责"不漂"。 */
  att->angle_roll_deg =
      (ATTITUDE_ALPHA * (att->angle_roll_deg + (gyro_roll_rate * dt_s)))
      + ((1.0f - ATTITUDE_ALPHA) * acc_roll);

  att->angle_pitch_deg =
      (ATTITUDE_ALPHA * (att->angle_pitch_deg + (gyro_pitch_rate * dt_s)))
      + ((1.0f - ATTITUDE_ALPHA) * acc_pitch);

  /* 限幅：超过 ±90° 在物理上已经翻过去了，这里夹住防止数值跑飞 */
  att->angle_roll_deg =
      clamp_float(att->angle_roll_deg, -ATTITUDE_LIMIT_DEG, ATTITUDE_LIMIT_DEG);
  att->angle_pitch_deg =
      clamp_float(att->angle_pitch_deg, -ATTITUDE_LIMIT_DEG, ATTITUDE_LIMIT_DEG);
}
