/**
  ******************************************************************************
  * @file    mpu6050.h
  * @brief   MPU6050 六轴传感器驱动（I2C，直接读写寄存器）
  *
  * 【本工程采用的配置】
  *   加速度量程  ±2 g      → 16384 个数字代表 1g
  *   陀螺仪量程  ±250 °/s  → 131 个数字代表 1°/s
  *   数字滤波    44Hz（加速度）/ 42Hz（陀螺仪）
  *   采样率      1000Hz / (1+4) = 200Hz
  *
  * 【寄存器是什么】
  *   芯片内部有很多编号为 0x00~0x75 的"小抽屉"，每个抽屉存一个字节。
  *   写配置 = 往某个抽屉写一个字节；读数据 = 从某个抽屉开始连续读几个字节。
  *   下面这些 MPU6050_REG_xxx 就是常用抽屉的编号。
  ******************************************************************************
  */

#ifndef __MPU6050_H
#define __MPU6050_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>

/* ============================== 寄存器编号 ================================ */
#define MPU6050_REG_SMPLRT_DIV      0x19U   /* 采样率分频 */
#define MPU6050_REG_CONFIG          0x1AU   /* 数字低通滤波配置 */
#define MPU6050_REG_GYRO_CONFIG     0x1BU   /* 陀螺仪量程 */
#define MPU6050_REG_ACCEL_CONFIG    0x1CU   /* 加速度量程 */
#define MPU6050_REG_ACCEL_XOUT_H    0x3BU   /* 数据区起点：从这里开始连续 14 字节 */
#define MPU6050_REG_PWR_MGMT_1      0x6BU   /* 电源管理 1：睡眠/复位/时钟源 */
#define MPU6050_REG_PWR_MGMT_2      0x6CU   /* 电源管理 2：各轴开关 */
#define MPU6050_REG_WHO_AM_I        0x75U   /* "我是谁"：正常 MPU6050 返回 0x68 */

/* WHO_AM_I 的期望值。芯片实际可能返回 0x68/0x70/0x72（不同型号），驱动会兼容。 */
#define MPU6050_WHO_AM_I_VALUE      0x68U

/* ============================== 返回状态 ================================== */
typedef enum
{
  MPU6050_OK          = 0U,   /* 成功 */
  MPU6050_ERROR_I2C   = 1U,   /* 通信失败：没人应答 / 超时 */
  MPU6050_ERROR_ID    = 2U    /* 有应答，但 WHO_AM_I 不是 MPU6xxx 系列 */
} MPU6050_Status;

/* ============================== 一次采样数据 ============================== */
/* 这些都是"原始值"，没有换算成 g 或 °/s。换算关系见 README。 */
typedef struct
{
  int16_t accel_x;    /* 加速度 X 原始值（±2g 档，16384 = 1g） */
  int16_t accel_y;    /* 加速度 Y */
  int16_t accel_z;    /* 加速度 Z（平放时约 +16384） */
  int16_t temp_raw;   /* 温度原始值（换算：℃ = raw/340 + 36.53） */
  int16_t gyro_x;     /* 陀螺仪 X 原始值（±250°/s 档，131 = 1°/s） */
  int16_t gyro_y;     /* 陀螺仪 Y */
  int16_t gyro_z;     /* 陀螺仪 Z */
} MPU6050_Raw;

/* ============================== 对外函数 ================================== */

/**
  * @brief  初始化（唤醒 + 配置量程/滤波/采样率）
  * @param  hi2c  已初始化好的 I2C 句柄（main.c 里传 &hi2c1）
  * @param  addr7 7 位地址：0x68（AD0 接 GND）或 0x69（AD0 接 VCC）
  * @retval MPU6050_OK 表示成功
  */
MPU6050_Status MPU6050_Init(I2C_HandleTypeDef *hi2c, uint16_t addr7);

/** @brief 返回当前使用的 7 位地址（调试用） */
uint16_t MPU6050_GetAddress(void);

/** @brief 返回 WHO_AM_I 读到的值；从没读到过就是 0（屏幕上的 ID:xx 用它） */
uint8_t MPU6050_GetDeviceId(void);

/**
  * @brief  一次读出 14 字节原始数据（加速度 XYZ + 温度 + 陀螺仪 XYZ）
  * @param  raw 结果放这里，不能传空指针
  * @retval MPU6050_OK 表示读到有效数据
  */
MPU6050_Status MPU6050_ReadRaw(MPU6050_Raw *raw);

/**
  * @brief  温度换算：原始值 → 0.1℃ 为单位的整数（365 表示 36.5℃）
  * @note   公式：T(℃) = raw / 340 + 36.53，全程整数运算
  */
int16_t MPU6050_TemperatureDeciCelsius(int16_t temp_raw);

#ifdef __cplusplus
}
#endif

#endif /* __MPU6050_H */
