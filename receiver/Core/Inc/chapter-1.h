/* chapter-1.h
 * 章节 1 的所有功能实现都集中在 chapter-1.c 中，本头文件对外暴露其
 * 函数原型与共享变量，供 chapter-2（以及 main.c）调用。
 */
#ifndef __CHAPTER_1_H
#define __CHAPTER_1_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"      /* HAL 类型、GPIO_PIN_x、INx_x 引脚宏、USART1_IRQn 等 */
#include <stdbool.h>   /* bool */
#include <stdint.h>    /* int16_t / uint8_t / uint16_t */

/* ---- CubeMX 生成的句柄（本体定义在 main.c），chapter-1 内部使用 ---- */
extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim3;
extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart3;

/* ---- chapter-1 对外共享的全局变量 ---- */
extern volatile uint8_t uart_rx_byte;  /* USART1 中断当前收到的字节，chapter-2 用它重新挂起接收 */
extern int16_t forward_speed;          /* 协议解析出的前进速度 */
extern int16_t turn_speed;             /* 协议解析出的转向速度 */

/* ---- chapter-1 对外函数原型 ---- */
void    init_pwm_led(void);
void    init_motor(void);
bool    check_button_pressed(void);
int     update_breathing_led(bool breathing);
void    print(const char *fmt, ...);
void    set_motor_speed(int motor_id, int speed);
void    drive(int forward_speed, int turn_speed);
bool    uart_rx_available(void);
uint8_t uart_rx_read(void);
void    uart_handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __CHAPTER_1_H */
