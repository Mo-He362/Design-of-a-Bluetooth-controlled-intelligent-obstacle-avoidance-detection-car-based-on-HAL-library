/**
  ******************************************************************************
  * @file    stm32f1xx_hal_msp.c
  * @brief   板级支持代码（MSP = MCU Support Package）：时钟、引脚、SWD
  *
  * 【为什么需要这个文件】
  *   HAL 库只负责"外设逻辑"（怎么发一个 I2C 字节），但"引脚怎么配、外设时钟怎么开"
  *   属于具体板子的事，ST 把这些留给用户实现，并以 HAL_xxx_MspInit() 的形式回调。
  *   所以 HAL_I2C_Init() 内部会自动调用本文件的 HAL_I2C_MspInit()。
  ******************************************************************************
  */

#include "main.h"

/**
  * @brief  全局 MCU 初始化，HAL_Init() 里会自动调用一次
  * @note   SWD 就是在这里"保住"的：
  *           1. 先打开 AFIO 时钟（不打开的话下面那行写不进去）；
  *           2. 把 SWJ_CFG 设成"关 JTAG、保留 SWD"——PA13(SWDIO)、PA14(SWCLK)
  *              继续归调试口使用，而 JTAG 专用的 PB3/PB4/PA15 被释放成普通 IO。
  *              这一步不会碰 I2C1 的任何引脚。
  *         另外打开 DBGMCU，让程序进低功耗时调试器也不掉线。
  */
void HAL_MspInit(void)
{
  /* AFIO（复用功能重映射控制器）的时钟。改 SWJ_CFG 之前必须先开它。 */
  __HAL_RCC_AFIO_CLK_ENABLE();

  /* 关键一行：JTAG 关掉，SWD 保留。
     这样你随时能接 ST-Link 烧录/调试，不会"烧进去就连不上"。
     同时 PB3、PB4、PA15 从 JTAG 专用脚变成可自由使用的普通 IO。 */
  __HAL_AFIO_REMAP_SWJ_NOJTAG();

  /* 分别允许在 睡眠 / 停止 / 待机 模式下继续调试（否则一进低功耗就断连） */
  HAL_DBGMCU_EnableDBGSleepMode();
  HAL_DBGMCU_EnableDBGStopMode();
  HAL_DBGMCU_EnableDBGStandbyMode();
}

/**
  * @brief  I2C1 的引脚和时钟：PB6 = SCL，PB7 = SDA（默认映射，不需要重映射）
  * @note   引脚必须配成"复用开漏"：芯片只能把线拉低，高电平靠模块上的
  *         4.7k 上拉电阻拉回来——这是 I2C 总线的电气规定。
  */
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
  GPIO_InitTypeDef gpio = {0};   /* 引脚配置结构体，先清零 */

  if (hi2c->Instance == I2C1)    /* 只处理 I2C1（以后加 I2C2 就在这里加分支） */
  {
    __HAL_RCC_GPIOB_CLK_ENABLE();   /* 打开 GPIOB 时钟，否则下面写寄存器无效 */

    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_7;   /* 同时配 PB6 和 PB7 */
    gpio.Mode = GPIO_MODE_AF_OD;          /* 复用功能 + 开漏（I2C 必须开漏） */
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;    /* 高速（400kHz 需要陡一点的边沿） */
    HAL_GPIO_Init(GPIOB, &gpio);          /* 写入寄存器，配置生效 */

    __HAL_RCC_I2C1_CLK_ENABLE();          /* 打开 I2C1 外设自己的时钟 */
  }
}

/* 关闭 I2C1 时调用（本工程没用到，但 HAL 要求成对提供） */
void HAL_I2C_MspDeInit(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance == I2C1)
  {
    __HAL_RCC_I2C1_CLK_DISABLE();                        /* 关外设时钟 */
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_6 | GPIO_PIN_7);     /* 引脚恢复默认 */
  }
}

/**
  * @brief  ADC1 的引脚和时钟：PA0 = 摇杆 X（IN0），PA1 = 摇杆 Y（IN1）
  * @note   模拟输入必须配成 GPIO_MODE_ANALOG：这时引脚的数字部分被断开，
  *         既不带上拉也不带下拉，直接接到 ADC 的采样电路上。
  *         注意 PA0/PA1 不是 5V 容忍脚，摇杆一定只能用 3.3V 供电。
  */
void HAL_ADC_MspInit(ADC_HandleTypeDef *hadc)
{
  GPIO_InitTypeDef gpio = {0};

  if (hadc->Instance == ADC1)
  {
    __HAL_RCC_GPIOA_CLK_ENABLE();   /* 打开 GPIOA 时钟 */
    __HAL_RCC_ADC1_CLK_ENABLE();    /* 打开 ADC1 外设时钟 */

    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;   /* PA0 和 PA1 */
    gpio.Mode = GPIO_MODE_ANALOG;         /* 模拟输入（不是输入、不是复用） */
    HAL_GPIO_Init(GPIOA, &gpio);
  }
}

/* 关闭 ADC1 时调用（本工程没用到，这里保持成对） */
void HAL_ADC_MspDeInit(ADC_HandleTypeDef *hadc)
{
  if (hadc->Instance == ADC1)
  {
    __HAL_RCC_ADC1_CLK_DISABLE();
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_0 | GPIO_PIN_1);
  }
}

/**
  * @brief  USART1 的引脚和时钟：PA9 = TX（接 HC-05 的 RXD），PA10 = RX（接 TXD）
  * @note   TX 配成"复用推挽"（由串口外设驱动）；RX 配成输入并打开上拉，
  *         这样模块没接时引脚不会悬空乱跳。115200 8N1。
  */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
  GPIO_InitTypeDef gpio = {0};

  if (huart->Instance == USART1)
  {
    __HAL_RCC_GPIOA_CLK_ENABLE();    /* PA9 / PA10 都在 GPIOA */
    __HAL_RCC_USART1_CLK_ENABLE();   /* 打开 USART1 外设时钟 */

    /* TX：复用推挽输出 */
    gpio.Pin = GPIO_PIN_9;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* RX：输入 + 上拉（模块没接时保持高电平） */
    gpio.Pin = GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &gpio);
  }
}

/* 关闭 USART1 时调用（本工程没用到，这里保持成对） */
void HAL_UART_MspDeInit(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    __HAL_RCC_USART1_CLK_DISABLE();
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9 | GPIO_PIN_10);
  }
}
