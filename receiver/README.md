# 小车本体固件（接收端）

基于 **STM32F103C8T6 + HAL 库**，用 **HC-05 蓝牙**接收遥控器发来的控制帧，
驱动左右电机、读编码器测速、做速度 PID，并用超声波 + 舵机实现自动避障。

> 遥控器端（发射端）的固件在本仓库**根目录**，两边使用同一套控制帧格式，
> 详见根目录 `README.md` 的「控制帧」一节。

## 1. 这份代码的结构

```
receiver/
├── Core/
│   ├── Src/
│   │   ├── main.c             CubeMX 生成的初始化（时钟/GPIO/USART/TIM/USB）
│   │   ├── chapter-1.c        第 1 章：PWM 调光、串口收发等基础实验
│   │   ├── chapter-2.c        第 2 章：速度 PID、编码器、超声波、舵机扫描、自动避障
│   │   ├── stm32f1xx_it.c     中断服务函数
│   │   └── stm32f1xx_hal_msp.c 板级初始化（引脚/时钟）
│   └── Inc/                   对应头文件 + stm32f1xx_hal_conf.h
├── Drivers/                   STM32F1 HAL + CMSIS
├── Middlewares/               USB 设备中间件（CubeMX 生成）
├── USB_DEVICE/                USB 描述符与初始化
├── cmake/                     toolchain / flags / files（STM32Cube for VSCode 结构）
├── DIANDAOBUSHIHANDAO.ioc     CubeMX 工程文件（改外设请用它重新生成）
├── CMakeLists.txt / CMakePresets.json / startup / 链接脚本
└── README.md                  本文件
```

`main.c` 里只做初始化，真正的业务逻辑由 `chapter_main()`（在 `chapter-2.c` 中）接管。

## 2. 主要功能

| 模块 | 说明 |
|---|---|
| 蓝牙收帧 | `uart_handler_control()`：状态机解析 `0xA5 ctrl fwd turn checksum 0x5A` |
| 速度闭环 | 编码器计数 + 增量式 PID，20ms 周期更新电机 PWM |
| 电机驱动 | TIM 通道输出 PWM + 方向 GPIO（具体通道见 `.ioc`） |
| 超声波测距 | 定时器输入捕获回波，换算距离 |
| 舵机扫描 | TIM4 输出 50Hz PWM，带动舵机左右扫 |
| 自动避障 | `auto_drive_logic()`：根据雷达结果决定转向/停车 |
| USB | USB 设备（可用于虚拟串口/调试） |

> 协议细节（控制位含义、int8 范围、校验和）与发射端完全一致，见根目录 README。

## 3. 引脚（以 `DIANDAOBUSHIHANDAO.ioc` 为准）

| 引脚 | 功能 |
|---|---|
| PA9 / PA10 | **USART1 TX/RX → HC-05**（115200 8N1） |
| PB10 / PB11 | USART3 TX/RX（115200，第二路串口） |
| PA6 / PA7 | TIM3_CH1 / CH2（PWM，电机） |
| PA1 | TIM2_CH2（PWM，chapter-1 用于调光） |
| PB6 | TIM4_CH1（舵机 PWM，50Hz） |
| PA2 ~ PA5 | EXTI2 ~ EXTI5（按键/输入） |
| PB12 ~ PB15、PB7 | GPIO 输出（方向/使能等） |
| PB8 | GPIO 输入 |
| PA11 / PA12 | USB DM / DP |
| PA13 / PA14 | SWD（下载调试，保留） |

## 4. 编译与烧录

```powershell
cd receiver
cmake --preset Debug
cmake --build --preset Debug        # 产物：build/Debug/DIANDAOBUSHIHANDAO.elf/.hex
```

烧录与发射端相同（SWD + ST-Link）：

```powershell
STM32_Programmer_CLI.exe -c port=SWD mode=UR reset=HWrst `
    -w build\Debug\DIANDAOBUSHIHANDAO.hex -v -rst
```

如果列表里有多个探针（克隆 ST-Link 常见的“幽灵探针”），加 `index=1`
或把 ST-Link 重插一次清掉幽灵条目。

## 5. 上电顺序建议

1. 先给小车装电池、打开总电源（此时电机应不动：遥控器上电默认“关机”，发的是全 0 帧）；
2. 打开遥控器，等蓝牙自动配对（HC-05 的指示灯从快闪变双慢闪）；
3. 按遥控器**总开关键** → 屏幕弹出 `POWER ON` → 车才响应；
4. 需要自动避障时，按**模式键**切到 `MODE AUTO`；
5. 手动模式下按**摇杆下压**可以在“摇杆控制 / 陀螺仪控制”之间切换。
