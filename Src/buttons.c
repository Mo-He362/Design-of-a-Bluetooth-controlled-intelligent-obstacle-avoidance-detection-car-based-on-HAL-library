/**
  ******************************************************************************
  * @file    buttons.c
  * @brief   5 个按键：配置、采样、30ms 消抖、边沿检测
  ******************************************************************************
  */

#include "buttons.h"
#include "main.h"      /* 引脚宏（BTN_xxx_PIN / BTN_GPIO_PORT） */

/* 连续多少次采样电平一致才认账。10ms 一次 × 3 = 30ms 消抖 */
#define BTN_DEBOUNCE_COUNT   3U

/* 按键引脚表：顺序必须和 ButtonId 一致 */
static const uint16_t s_button_pin[BTN_COUNT] =
{
  BTN_POWER_PIN,     /* PA2 */
  BTN_MODE_PIN,      /* PA3 */
  BTN_FWD_PIN,       /* PA4 */
  BTN_BWD_PIN,       /* PA5 */
  BTN_JOY_SW_PIN     /* PA6 */
};

/* 消抖后的稳定状态：1 = 按住，0 = 松开 */
static uint8_t s_stable[BTN_COUNT];

/* "本次更新刚按下"的标志，只保持一个周期 */
static uint8_t s_edge[BTN_COUNT];

/* 消抖计数器：电平与稳定状态不同时累加 */
static uint8_t s_counter[BTN_COUNT];

void Buttons_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  uint8_t i;

  __HAL_RCC_GPIOA_CLK_ENABLE();       /* 5 个按键都在 GPIOA */

  /* 输入模式 + 内部上拉：按键不按时读高，按下（接 GND）读低 */
  gpio.Pin = BTN_POWER_PIN | BTN_MODE_PIN | BTN_FWD_PIN |
             BTN_BWD_PIN | BTN_JOY_SW_PIN;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BTN_GPIO_PORT, &gpio);

  /* 上电时都当作"松开"，免得一上电就触发一次"刚按下" */
  for (i = 0U; i < (uint8_t)BTN_COUNT; i++)
  {
    s_stable[i] = 0U;
    s_edge[i] = 0U;
    s_counter[i] = 0U;
  }
}

void Buttons_Update(void)
{
  uint8_t i;

  for (i = 0U; i < (uint8_t)BTN_COUNT; i++)
  {
    /* 读引脚：RESET（低）表示按下 → 逻辑 1 */
    uint8_t raw = (HAL_GPIO_ReadPin(BTN_GPIO_PORT, s_button_pin[i]) == GPIO_PIN_RESET)
                  ? 1U : 0U;

    /* 每个周期先清掉上一次的"刚按下"标志 */
    s_edge[i] = 0U;

    if (raw == s_stable[i])
    {
      s_counter[i] = 0U;      /* 和稳定状态一致，计数器清零 */
    }
    else if (++s_counter[i] >= BTN_DEBOUNCE_COUNT)
    {
      s_stable[i] = raw;      /* 连续 3 次都不同 → 承认状态改变 */
      s_counter[i] = 0U;

      if (raw != 0U)
      {
        s_edge[i] = 1U;       /* 从松开变按下 → 产生一次边沿事件 */
      }
    }
    else
    {
      /* 还在消抖中，这一周期不动 */
    }
  }
}

uint8_t Buttons_IsDown(ButtonId id)
{
  if (id >= BTN_COUNT)
  {
    return 0U;
  }
  return s_stable[id];
}

uint8_t Buttons_JustPressed(ButtonId id)
{
  if (id >= BTN_COUNT)
  {
    return 0U;
  }
  return s_edge[id];
}
