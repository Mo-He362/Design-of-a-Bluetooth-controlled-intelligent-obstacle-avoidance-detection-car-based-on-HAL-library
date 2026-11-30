/**
  ******************************************************************************
  * @file    joystick.c
  * @brief   双轴摇杆 ADC 读取与数值映射
  *
  * 【怎么读】
  *   1. 配置 ADC 时钟 = PCLK2/6 = 12MHz（F103 规定 ADCCLK 不能超过 14MHz）；
  *   2. 上电做一次自校准（HAL_ADCEx_Calibration_Start），提高精度；
  *   3. 每次读：切到 X 通道 → 启动 → 等转换完成 → 取值 → 停；
  *              切到 Y 通道 → 启动 → 等转换完成 → 取值 → 停。
  *   一次转换约 7µs，两路加起来十几 µs，100Hz 采样完全没负担。
  ******************************************************************************
  */

#include "joystick.h"

/* ADC1 的句柄（本文件私有） */
static ADC_HandleTypeDef s_adc1;

/* ---------------------------- 读一个通道的原始值 -------------------------- */
/* 参数 channel 是 ADC_CHANNEL_0 / ADC_CHANNEL_1 这类宏。
   返回 12 位原始值（0~4095）；读失败返回 0。 */
static uint16_t joystick_read_channel(uint32_t channel)
{
  ADC_ChannelConfTypeDef cfg = {0};
  uint16_t value = 0U;

  /* 指定要转换哪个通道、排在第 1 个、采样时间 71.5 个 ADC 时钟
     （采样时间越长，对高内阻的信号源越友好；摇杆电位器一般 10k，71.5 足够） */
  cfg.Channel = channel;
  cfg.Rank = ADC_REGULAR_RANK_1;
  cfg.SamplingTime = ADC_SAMPLETIME_71CYCLES_5;

  if (HAL_ADC_ConfigChannel(&s_adc1, &cfg) != HAL_OK)
  {
    return 0U;
  }

  /* 启动一次软件触发的转换 */
  if (HAL_ADC_Start(&s_adc1) != HAL_OK)
  {
    return 0U;
  }

  /* 等转换完成（最多等 5ms，实际约 7µs） */
  if (HAL_ADC_PollForConversion(&s_adc1, 5U) == HAL_OK)
  {
    value = (uint16_t)HAL_ADC_GetValue(&s_adc1);
  }

  /* 停掉，下一路重新配置 */
  (void)HAL_ADC_Stop(&s_adc1);

  return value;
}

/* ---------------------------- 12 位 → -127~128 ---------------------------- */
/* 右移 4 位：0~4095 变成 0~255；再减 127：变成 -127~128。
   注意这是"unsigned 减 int"的运算，结果用 int16_t 接住即可。 */
static int16_t joystick_map(uint16_t raw)
{
  return (int16_t)((int16_t)(raw >> 4) - 127);
}

/* -------------------------------- 对外函数 -------------------------------- */

uint8_t Joystick_Init(void)
{
  RCC_PeriphCLKInitTypeDef clk = {0};

  /* ADC 时钟选择：APB2(72MHz) / 6 = 12MHz */
  clk.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  clk.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&clk) != HAL_OK)
  {
    return 1U;
  }

  /* ADC1：单通道、单次、软件触发、数据右对齐 */
  s_adc1.Instance = ADC1;
  s_adc1.Init.ScanConvMode = ADC_SCAN_DISABLE;        /* 一次只转一个通道 */
  s_adc1.Init.ContinuousConvMode = DISABLE;           /* 不连续转换 */
  s_adc1.Init.DiscontinuousConvMode = DISABLE;
  s_adc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;  /* 软件启动 */
  s_adc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;        /* 结果右对齐，0~4095 */
  s_adc1.Init.NbrOfConversion = 1U;

  /* HAL_ADC_Init 内部会调用 HAL_ADC_MspInit()（配 PA0/PA1 为模拟输入、开 ADC 时钟） */
  if (HAL_ADC_Init(&s_adc1) != HAL_OK)
  {
    return 1U;
  }

  /* 自校准：芯片出厂会有一个小偏差，校准一次能明显减小两路的零点差 */
  if (HAL_ADCEx_Calibration_Start(&s_adc1) != HAL_OK)
  {
    return 1U;
  }

  return 0U;
}

uint8_t Joystick_Read(int16_t *x, int16_t *y)
{
  if ((x == NULL) || (y == NULL))
  {
    return 1U;
  }

  *x = joystick_map(joystick_read_channel(JOYSTICK_ADC_CH_X));
  *y = joystick_map(joystick_read_channel(JOYSTICK_ADC_CH_Y));

  return 0U;
}
