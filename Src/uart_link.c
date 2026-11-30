/**
  ******************************************************************************
  * @file    uart_link.c
  * @brief   USART1 初始化与阻塞发送（115200 8N1）
  ******************************************************************************
  */

#include "uart_link.h"
#include "main.h"      /* Error_Handler / APP_UART_BAUDRATE */

/* USART1 的句柄（本文件私有） */
static UART_HandleTypeDef s_uart1;

void UartLink_Init(void)
{
  s_uart1.Instance = USART1;

  s_uart1.Init.BaudRate = APP_UART_BAUDRATE;          /* 115200 */
  s_uart1.Init.WordLength = UART_WORDLENGTH_8B;       /* 8 个数据位 */
  s_uart1.Init.StopBits = UART_STOPBITS_1;            /* 1 个停止位 */
  s_uart1.Init.Parity = UART_PARITY_NONE;             /* 无校验 */
  s_uart1.Init.Mode = UART_MODE_TX_RX;                /* 收 + 发（本工程只发） */
  s_uart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;       /* 无硬件流控 */
  s_uart1.Init.OverSampling = UART_OVERSAMPLING_16;   /* 16 倍过采样（标准） */

  /* HAL_UART_Init 内部会调用 HAL_UART_MspInit()（配 PA9/PA10、开 USART1 时钟） */
  if (HAL_UART_Init(&s_uart1) != HAL_OK)
  {
    Error_Handler();
  }
}

uint8_t UartLink_Send(const uint8_t *data, uint16_t len)
{
  if ((data == NULL) || (len == 0U))
  {
    return 1U;
  }

  /* 阻塞发送：6 字节 @115200 约 0.5ms，50Hz 发送占用不到 3% CPU */
  if (HAL_UART_Transmit(&s_uart1, (uint8_t *)data, len, 10U) != HAL_OK)
  {
    return 1U;
  }

  return 0U;
}
