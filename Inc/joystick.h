/**
  ******************************************************************************
  * @file    joystick.h
  * @brief   双轴摇杆（KY-023 之类）：ADC1 读两路模拟电压 → -127~128
  *
  * 【接线】
  *   摇杆 VCC  -> 3.3V   （必须 3.3V！PA0/PA1 是模拟脚，不耐 5V）
  *   摇杆 GND  -> GND
  *   摇杆 VRx  -> PA0    （ADC1_IN0）
  *   摇杆 VRy  -> PA1    （ADC1_IN1）
  *   摇杆 SW   -> 不接   （按键这个工程不用）
  *
  * 【数值约定】
  *   STM32 的 ADC 是 12 位：0 ~ 4095。
  *   先右移 4 位得到 0 ~ 255，再减 127，得到 -127 ~ 128：
  *       raw = 0     -> 0   - 127 = -127
  *       raw = 2048  -> 128 - 127 = +1   （中心附近）
  *       raw = 4095  -> 255 - 127 = +128
  *   正好覆盖 -127 ~ 128 这 256 个数。
  ******************************************************************************
  */

#ifndef __JOYSTICK_H
#define __JOYSTICK_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>

/* 两个轴接的 ADC 通道：PA0 = IN0（X），PA1 = IN1（Y） */
#define JOYSTICK_ADC_CH_X       ADC_CHANNEL_0
#define JOYSTICK_ADC_CH_Y       ADC_CHANNEL_1

/* 映射后的取值范围（写出来是为了让调用者知道边界） */
#define JOYSTICK_VALUE_MIN      (-127)
#define JOYSTICK_VALUE_MAX      (128)

/**
  * @brief  初始化 ADC1（12 位、软件触发、单次转换）并做一次自校准
  * @retval 0 成功，非 0 失败
  */
uint8_t Joystick_Init(void);

/**
  * @brief  读一次双轴
  * @param  x 输出：X 轴，-127 ~ 128
  * @param  y 输出：Y 轴，-127 ~ 128
  * @retval 0 成功
  */
uint8_t Joystick_Read(int16_t *x, int16_t *y);

#ifdef __cplusplus
}
#endif

#endif /* __JOYSTICK_H */
