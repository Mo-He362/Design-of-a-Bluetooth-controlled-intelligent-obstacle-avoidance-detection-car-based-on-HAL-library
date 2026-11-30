/**
  ******************************************************************************
  * @file    main.h
  * @brief   工程公共定义：引脚、I2C、采样率、小球显示参数
  *
  * 【接线（和之前完全一样，没有新增引脚）】
  *   PB6  -> MPU6050 和 SSD1306 的 SCL   （I2C1，开漏，模块自带 4.7k 上拉）
  *   PB7  -> MPU6050 和 SSD1306 的 SDA   （I2C1，开漏）
  *   PA13 -> SWDIO（ST-Link，"Serial Wire" 模式）
  *   PA14 -> SWCLK（ST-Link）
  *   PC13 -> 板载 LED（心跳指示，低电平点亮）
  *
  * 【这个文件是干什么的】
  *   把"可能要改的东西"集中放在这里，改一处就生效。
  ******************************************************************************
  */

#ifndef __MAIN_H     /* 防止头文件被重复包含（C 语言的标准做法） */
#define __MAIN_H

#ifdef __cplusplus  /* 用 C++ 编译器时按 C 的方式链接 */
extern "C" {
#endif

#include "stm32f1xx_hal.h"   /* 厂商 HAL 库：各种 HAL_ 开头的函数都在这里声明 */
#include <stdint.h>          /* uint8_t / int16_t 这些固定宽度类型 */

/* ============================== I2C 与设备 ================================ */

/* I2C 速度。400000 = 400kHz；线长/上拉弱导致花屏时改成 100000 */
#define APP_I2C_CLOCK_HZ        400000U

/* OLED 地址：绝大多数是 0x3C，少数是 0x3D。程序先试 PRIMARY 再试 ALT */
#define APP_OLED_ADDR_PRIMARY   0x3CU
#define APP_OLED_ADDR_ALT       0x3DU

/* MPU6050 地址：AD0 接 GND = 0x68，接 VCC = 0x69 */
#define APP_MPU_ADDR_AD0_LOW    0x68U
#define APP_MPU_ADDR_AD0_HIGH   0x69U

/* ============================== 采样与显示 ================================ */

/* 采样周期（毫秒）。10ms = 100Hz：
   每 10ms 读一次传感器、跑一次互补滤波、必要时刷新小球。 */
#define APP_SAMPLE_PERIOD_MS    10U

/* 传感器掉线时是否显示"诊断页"：
   1 = 显示（能看到 NO ACK / SCAN 等信息，方便排查接线）
   0 = 只把屏幕清空（严格做到"只显示小球"，但掉线时是黑屏） */
#define APP_SHOW_FAULT_PAGE     1

/* ============================== 小球显示 ================================== */

/* 小球半径（像素）。半径 5 = 直径 11 像素，在 64x64 区域里比较好认 */
#define APP_BALL_RADIUS         6

/* 左侧 64x64 区域的中心（x=32, y=32）和右边界（x=63） */
#define APP_BALL_CENTER         32
#define APP_BALL_AREA_MAX       63

/* 球心离中心的最大偏移：中心 32 - 半径 6 - 1 = 25 像素，
   保证球整个都留在 64x64 区域内（球心范围 7~57） */
#define APP_BALL_MAX_OFFSET     (APP_BALL_CENTER - APP_BALL_RADIUS - 1)

/* 满量程角度：倾斜到 ±60° 时球正好贴到边界，再大就停在边上 */
#define APP_BALL_FULL_SCALE_DEG 60.0f

/* --- 方向微调：装好后如果发现球的方向不对，改这三个宏（0/1） --- */
/* 1 = 把"左右"和"上下"对调（模块贴装方向不同时需要） */
#define APP_BALL_SWAP_XY        0
/* 1 = 左右反向 */
#define APP_BALL_INVERT_X       0
/* 1 = 上下反向 */
#define APP_BALL_INVERT_Y       0

/* ============================== 右半边：摇杆球 ============================ */

/* 右半边 64x64 区域的中心（x = 64 + 32 = 96）和范围 */
#define APP_JOY_CENTER_X        96
#define APP_JOY_CENTER_Y        32
#define APP_JOY_AREA_X0         64
#define APP_JOY_AREA_X1         127

/* 摇杆值的正半轴最大幅值（映射范围是 -127 ~ 128，所以取 128 做满量程） */
#define APP_JOY_VALUE_MAX       128

/* 球心最大偏移：和左球完全一样（32 - 6 - 1 = 25），左右对称 */
#define APP_JOY_MAX_OFFSET      (APP_BALL_MAX_OFFSET)

/* --- 摇杆方向微调：装好后发现左右/上下反了，改这两个宏（0/1） --- */
/* 1 = 左右反向（推右球往左走时改这里） */
#define APP_JOY_INVERT_X        0
/* 1 = 上下反向（推上球往下走时改这里） */
#define APP_JOY_INVERT_Y        0

/* ============================== 按键（5 个） ============================== */
/* 全部接法：按键一端接 GND，另一端接下面这些脚（内部上拉，按下为低） */
#define BTN_GPIO_PORT           GPIOA
#define BTN_POWER_PIN           GPIO_PIN_2   /* PA2 总开关 */
#define BTN_MODE_PIN            GPIO_PIN_3   /* PA3 自动 / 手动 */
#define BTN_FWD_PIN             GPIO_PIN_4   /* PA4 前进 */
#define BTN_BWD_PIN             GPIO_PIN_5   /* PA5 后退 */
#define BTN_JOY_SW_PIN          GPIO_PIN_6   /* PA6 摇杆下压（切换数据源） */

/* ============================== 蓝牙串口（HC-05） ========================= */
/* USART1：PA9 = TX -> HC-05 RXD，PA10 = RX <- HC-05 TXD，115200 8N1 */
#define APP_UART_BAUDRATE       115200U

/* 控制帧发送周期：20ms = 50Hz（6 字节 @115200 约 0.5ms，占用很小） */
#define APP_TX_PERIOD_MS        20U

/* ============================== 中央悬浮窗 ================================ */
/* 状态变化时弹窗显示多久（毫秒） */
#define APP_TOAST_MS            1000U

/* ============================== 板载 LED ================================== */
#define LED_PIN                 GPIO_PIN_13
#define LED_GPIO_PORT           GPIOC

/* ============================== 函数声明 ================================== */
void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
