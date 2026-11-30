/**
  ******************************************************************************
  * @file    mpu6050.c
  * @brief   MPU6050 驱动：初始化 + 一次突发读出 14 字节原始数据
  *
  * 【思路】
  *   MPU6050 内部是一堆"编号的小抽屉"（寄存器）。写配置 = 往某个编号的抽屉写一个字节；
  *   读数据 = 从某个编号开始连续读若干字节。
  *   所以整个驱动只有两层：
  *     底层：MPU6050_WriteReg / MPU6050_ReadReg  —— 读写一个抽屉
  *     上层：MPU6050_Init（按顺序写几个配置抽屉）
  *           MPU6050_ReadRaw（从 0x3B 开始一次读 14 字节）
  ******************************************************************************
  */

#include "mpu6050.h"

/* 一次 I2C 传输最多等 50ms，超时就算失败（防止总线被拉死时程序卡住） */
#define MPU6050_I2C_TIMEOUT_MS  50U

/* ---- 模块内部状态（static = 只能本文件访问，外面看不到） ---- */
static I2C_HandleTypeDef *s_hi2c = NULL;  /* 用哪条 I2C（由 Init 传入） */
static uint16_t s_addr7 = 0U;             /* 用的 7 位地址：0x68 或 0x69 */
static uint8_t  s_device_id = 0U;         /* WHO_AM_I 读到的值 */

/* ============================== 读写一个寄存器 ============================ */
/* 往 reg 号抽屉里写一个字节。返回值：MPU6050_OK 成功，MPU6050_ERROR_I2C 失败。 */
static MPU6050_Status MPU6050_WriteReg(uint8_t reg, uint8_t value)
{
  /* HAL_I2C_Mem_Write 参数说明：
       第 1 个：用哪条 I2C
       第 2 个：从机地址（必须是 8 位，所以 7 位地址左移 1 位）
       第 3 个：寄存器编号（要写哪个抽屉）
       第 4 个：寄存器地址是 8 位还是 16 位（MPU6050 是 8 位）
       第 5 个：要写的数据放在哪（这里就是变量 value 的地址）
       第 6 个：写几个字节（这里 1 个）
       第 7 个：超时毫秒 */
  if (HAL_I2C_Mem_Write(s_hi2c,
                        (uint16_t)(s_addr7 << 1),
                        (uint16_t)reg,
                        I2C_MEMADD_SIZE_8BIT,
                        &value,
                        1U,
                        MPU6050_I2C_TIMEOUT_MS) != HAL_OK)
  {
    return MPU6050_ERROR_I2C;   /* 没人应答 / 超时 → 失败 */
  }
  return MPU6050_OK;
}

/* 从 reg 号抽屉读一个字节，结果存到 value 指向的变量里。 */
static MPU6050_Status MPU6050_ReadReg(uint8_t reg, uint8_t *value)
{
  if (HAL_I2C_Mem_Read(s_hi2c,
                       (uint16_t)(s_addr7 << 1),
                       (uint16_t)reg,
                       I2C_MEMADD_SIZE_8BIT,
                       value,          /* 读到的东西放这里 */
                       1U,             /* 读 1 个字节 */
                       MPU6050_I2C_TIMEOUT_MS) != HAL_OK)
  {
    return MPU6050_ERROR_I2C;
  }
  return MPU6050_OK;
}

/* ============================== 对外函数 ================================== */

/**
  * @brief  初始化 MPU6050
  * @param  hi2c  已经初始化好的 I2C 句柄（main.c 里的 &hi2c1）
  * @param  addr7 7 位地址：AD0 接 GND 是 0x68，接 VCC 是 0x69
  * @retval MPU6050_OK 成功；MPU6050_ERROR_I2C 通信失败；MPU6050_ERROR_ID 型号不对
  */
MPU6050_Status MPU6050_Init(I2C_HandleTypeDef *hi2c, uint16_t addr7)
{
  /* 防御：万一传进来空指针，直接返回失败，不要往下跑 */
  if (hi2c == NULL)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 保存这次要用的句柄和地址，后面的读写函数都靠它俩 */
  s_hi2c = hi2c;
  s_addr7 = addr7;

  /* 先把 ID 清零：如果后面连 WHO_AM_I 都读不到，它就一直是 0，
     main.c 正好用"who == 0"来判断"根本没应答" */
  s_device_id = 0U;

  /* 模块上电后内部要复位，等 50ms 再说话（新手最常忽略的一步） */
  HAL_Delay(50U);

  /* 先"敲门"：这个地址有人应答吗？试 3 次，每次超时 50ms。
     没应答就直接返回失败——省得后面每个读写都等超时，界面卡顿。 */
  if (HAL_I2C_IsDeviceReady(hi2c, (uint16_t)(addr7 << 1), 3U, 50U) != HAL_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 读 0x75 号抽屉（WHO_AM_I，"你是谁"），顺便存进 s_device_id */
  if (MPU6050_ReadReg(MPU6050_REG_WHO_AM_I, &s_device_id) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 校验型号。WHO_AM_I 的第 6~1 位才是型号，所以先 &0x7E 掩掉头尾：
       0x68 = MPU6050 / MPU6000
       0x70 = MPU6500 / MPU9250
       0x72 = MPU9255
     这几种是引脚兼容的克隆片，寄存器用法一样，所以都放行；
     真实的 ID 会显示在屏幕上（ID:68 之类），方便你判断买到的是哪种。 */
  {
    uint8_t id = (uint8_t)(s_device_id & 0x7EU);

    if ((id != (uint8_t)(MPU6050_WHO_AM_I_VALUE & 0x7EU)) &&
        (id != 0x70U) && (id != 0x72U))
    {
      return MPU6050_ERROR_ID;   /* 应答了，但不是 MPU6xxx 系列 */
    }
  }

  /* ---- 以下就是按手册顺序写配置寄存器 ---- */

  /* 0x6B 写 0x80：软复位（把芯片恢复到出厂状态） */
  if (MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x80U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }
  HAL_Delay(100U);   /* 复位需要时间，手册要求等 100ms */

  /* 0x6B 写 0x01：退出睡眠，时钟源选"X 轴陀螺仪 PLL"（比内部 RC 更稳） */
  if (MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x01U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }
  HAL_Delay(10U);    /* 等时钟稳定 */

  /* 0x6C 写 0x00：六个轴全部打开（0 表示不睡眠任何轴） */
  if (MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_2, 0x00U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 0x1A 写 0x03：数字低通滤波 DLPF=3（加速度 44Hz、陀螺 42Hz，滤掉高频抖动） */
  if (MPU6050_WriteReg(MPU6050_REG_CONFIG, 0x03U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 0x19 写 0x04：采样率 = 1000Hz / (1 + 4) = 200Hz */
  if (MPU6050_WriteReg(MPU6050_REG_SMPLRT_DIV, 0x04U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 0x1B 写 0x00：陀螺量程 ±250°/s（131 个数字代表 1°/s） */
  if (MPU6050_WriteReg(MPU6050_REG_GYRO_CONFIG, 0x00U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 0x1C 写 0x00：加速度量程 ±2g（16384 个数字代表 1g） */
  if (MPU6050_WriteReg(MPU6050_REG_ACCEL_CONFIG, 0x00U) != MPU6050_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  return MPU6050_OK;   /* 全部写完，初始化成功 */
}

/* 返回当前用的 7 位地址（调试用） */
uint16_t MPU6050_GetAddress(void)
{
  return s_addr7;
}

/* 返回 WHO_AM_I 读到的值（屏幕上的 ID:xx 就是它） */
uint8_t MPU6050_GetDeviceId(void)
{
  return s_device_id;
}

/**
  * @brief  读一次完整数据：加速度 XYZ + 温度 + 陀螺仪 XYZ
  * @param  raw 结果存到这里（由调用者提供结构体）
  * @note   一次读 14 字节，保证 7 个值来自同一时刻的同一批采样
  */
MPU6050_Status MPU6050_ReadRaw(MPU6050_Raw *raw)
{
  uint8_t data[14];   /* 临时存放读回来的 14 个字节 */

  /* 参数检查：结果指针为空、或还没初始化过 I2C，都直接失败 */
  if ((raw == NULL) || (s_hi2c == NULL))
  {
    return MPU6050_ERROR_I2C;
  }

  /* 从 0x3B（ACCEL_XOUT_H）开始连续读 14 个字节。
     0x3B 起的布局是固定的：
       data[0..1]   AX 高/低字节
       data[2..3]   AY
       data[4..5]   AZ
       data[6..7]   温度
       data[8..9]   GX
       data[10..11] GY
       data[12..13] GZ
     如果拆成 7 次单独读，中间隔了时间，7 个值就不是同一瞬间的了。 */
  if (HAL_I2C_Mem_Read(s_hi2c,
                       (uint16_t)(s_addr7 << 1),
                       MPU6050_REG_ACCEL_XOUT_H,
                       I2C_MEMADD_SIZE_8BIT,
                       data,
                       (uint16_t)sizeof(data),
                       MPU6050_I2C_TIMEOUT_MS) != HAL_OK)
  {
    return MPU6050_ERROR_I2C;
  }

  /* 把两个字节拼成一个 16 位有符号数：高字节左移 8 位，再或上低字节。
     int16_t 的范围是 -32768~32767，正好装得下传感器的输出。 */
  raw->accel_x  = (int16_t)(((uint16_t)data[0]  << 8) | (uint16_t)data[1]);
  raw->accel_y  = (int16_t)(((uint16_t)data[2]  << 8) | (uint16_t)data[3]);
  raw->accel_z  = (int16_t)(((uint16_t)data[4]  << 8) | (uint16_t)data[5]);
  raw->temp_raw = (int16_t)(((uint16_t)data[6]  << 8) | (uint16_t)data[7]);
  raw->gyro_x   = (int16_t)(((uint16_t)data[8]  << 8) | (uint16_t)data[9]);
  raw->gyro_y   = (int16_t)(((uint16_t)data[10] << 8) | (uint16_t)data[11]);
  raw->gyro_z   = (int16_t)(((uint16_t)data[12] << 8) | (uint16_t)data[13]);

  return MPU6050_OK;
}

/**
  * @brief  把温度的原始值换算成"0.1℃ 为单位的整数"（365 表示 36.5℃）
  * @note   公式：T(℃) = raw / 340 + 36.53
  */
int16_t MPU6050_TemperatureDeciCelsius(int16_t temp_raw)
{
  /* 全程不用浮点数：
       raw * 10 / 340 + 365  ≈ 0.1℃ 为单位的温度
     C 的整数除法是"向 0 截断"，为了四舍五入，正数先 +170、负数先 -170
     （170 就是 340 的一半），除完再加 365（36.5℃ 对应 365 个 0.1℃）。 */
  int32_t scaled = (int32_t)temp_raw * 10;   /* 先放大 10 倍，避免小数 */

  if (scaled >= 0)
  {
    scaled += 170;    /* 正数：加半个单位实现四舍五入 */
  }
  else
  {
    scaled -= 170;    /* 负数：减半个单位（向远离 0 的方向取整） */
  }
  scaled /= 340;      /* 除以 340，得到"偏离 36.53℃ 的 0.1℃ 数" */

  return (int16_t)(scaled + 365);   /* 加回 36.5℃ 的偏移量 */
}
