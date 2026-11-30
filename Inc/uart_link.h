/**
  ******************************************************************************
  * @file    uart_link.h
  * @brief   与 HC-05 蓝牙模块通信的串口（USART1，115200 8N1）
  *
  * 【接线】
  *   PA9  (USART1_TX) -> HC-05 的 RXD
  *   PA10 (USART1_RX) <- HC-05 的 TXD
  *   GND              -> HC-05 的 GND（必须共地）
  *   HC-05 VCC        -> 5V 或 3.3V（看模块版本；常见 ZS-040 支持 3.6~6V）
  *
  * 【参数】115200 波特率、8 个数据位、1 个停止位、无校验（8-N-1），无硬件流控。
  ******************************************************************************
  */

#ifndef __UART_LINK_H
#define __UART_LINK_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>

/** @brief 初始化 USART1（引脚在 HAL_UART_MspInit 里配置） */
void UartLink_Init(void);

/**
  * @brief 发送一段数据（阻塞，6 字节约 0.5ms @115200）
  * @retval 0 成功，非 0 失败
  */
uint8_t UartLink_Send(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __UART_LINK_H */
