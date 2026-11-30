# 基于 HAL 库的蓝牙遥控智能避障小车

本项目包含小车的**两套固件**，共用一个 6 字节的蓝牙控制帧协议：

| 目录 | 内容 |
|---|---|
| **仓库根目录**（本文件） | **遥控器端（发射端）**：MPU6050 姿态 + SSD1306 显示 + 双轴摇杆 + 5 个按键 + HC-05 发送 |
| **`receiver/`** | **小车本体（接收端）**：HC-05 收帧 → 速度 PID / 编码器测速 / 超声波避障 / 舵机扫描 / 自动模式 |

两端都基于 **STM32F103C8T6 + HAL 库**，USART 均为 **115200 8N1**，帧格式完全一致
（`0xA5 | ctrl | fwd | turn | 校验 | 0x5A`，详见下文「控制帧」）。

---

## 遥控器端（根目录）

用 STM32F103C8T6（Blue Pill）做一台无线遥控器：

- **左半边**：I2C1 读 MPU6050，做 **α = 0.98 的互补滤波**得到 pitch / roll，用小球位置表示倾斜；
- **右半边**：ADC 读双轴摇杆，12 位原始值映射到 **-127 ~ 128**，用小球位置表示摇杆状态；
- **USART1 → HC-05**：50 Hz 发送 6 字节控制帧（`0xA5 | ctrl | fwd | turn | 校验 | 0x5A`），
  fwd/turn 是 **int8**，中间为 0；
- **5 个按键**：总开关、自动/手动、前进、后退、摇杆下压（手动模式下切换“摇杆 / 陀螺仪”数据源）；
- **状态变化时**屏幕中央弹出 1 秒的悬浮窗（POWER ON/OFF、MODE AUTO/MANUAL、SOURCE JOYSTICK/GYRO）。

同时保留 **SWD** 调试/烧录接口。

- 显示效果预览：`doc/display_preview.png`（由 `tools/preview_display.py` 按固件同一套
  几何/栅格算法渲染，并自动校验两个球不越界）
- 协议自检：`python tools/check_protocol.py`（用解析端同一套逻辑反过来验证帧格式与校验和）
- 采样 / 滤波 / 显示：**100 Hz**；蓝牙发送：**50 Hz**
- Debug 构建：FLASH 约 27.4 KB / 64 KB，RAM 约 3.9 KB / 20 KB
- 编译：**0 warning**（`-Wall -Wextra -Wpedantic`），Debug 与 Release 均通过

> 小车本体（接收端）的说明见 [`receiver/README.md`](receiver/README.md)。

---

## 1. 显示效果

屏幕分成左右两个互不重叠的 **64×64 区域**，各有一个半径 6 像素的实心圆：

```
┌────────────────┬────────────────┐
│                │                │
│      ●         │         ●      │   ← 左：姿态球  右：摇杆球
│   (32,32)      │      (96,32)   │      都居中时在各自区域正中
│                │                │
└────────────────┴────────────────┘
   0        63   64         127
```

![双球显示效果](doc/display_preview.png)

**左半边：姿态球**（角度 → 位置，满量程 ±60°）

| 板子姿态 | 左球位置 | 球心坐标 |
|---|---|---|
| 平放（0°） | 正中 | (32, 32) |
| 右侧压低 30° | 向右偏 | (45, 32) |
| 左侧压低 30° | 向左偏 | (19, 32) |
| 前端抬起 30° | 向上偏 | (32, 19) |
| 前端压低 30° | 向下偏 | (32, 45) |
| 倾斜 ≥ 60° | 停在边界 | 偏移最大 ±25 px |

**右半边：摇杆球**（-127 ~ 128 → 位置，满量程就是 ±128）

| 摇杆值 | 右球位置 | 球心坐标 |
|---|---|---|
| X=0, Y=0（居中） | 正中 | (96, 32) |
| X=+96 | 向右偏 | (115, 32) |
| X=+128（最右） | 贴着右边 | (121, 32) |
| Y=-96（向上推） | 向上偏 | (96, 13) |
| X=+128, Y=+128 | 右下极限 | (121, 57) |
| X=-127, Y=-127 | 左上极限 | (71, 7) |

- 两个球的心都限制在**各自区域**内：左球心 7~57，右球心 71~121；
  球体永远不会越过 x=63/64 的中线，也永远不会被屏幕边缘切掉；
- 换算比例：左球 **25 px / 60°**，右球 **25 px / 128 个单位 ≈ 0.195 像素每单位**；
- 100 Hz 刷新，且只在球位置变化时才发数据；**两个区域各自局部刷新，互不干扰**；
- 板载 LED：正常时 **0.5 s 慢闪**；传感器掉线时 **0.1 s 快闪**（摇杆不受影响）。

### 1.1 摇杆数值怎么来的（12 位 → -127~128）

```
ADC 原始值 0 ~ 4095
  >> 4      →  0 ~ 255
  - 127     →  -127 ~ 128
```

| 摇杆位置 | ADC 原始值 | 映射结果 |
|---|---|---|
| 打到最左/最下 | 0 | **-127** |
| 居中 | 2047 / 2048 | **0 / +1** |
| 打到最右/最上 | 4095 | **+128** |

> 正好覆盖 -127 ~ 128 这 256 个数。因为范围是 256 宽而不是 257，中心落在 0 或 +1 上（差 1 个单位），
> 这是这种映射方式本身的性质；要绝对居中可以把 `APP_JOY_INVERT` 之外的偏移自行加一个常量。

### 1.2 互补滤波怎么算的

```
加速度计： angle_acc = atan2(...)          （静态准，但一抖就跳）
陀螺仪  ： angle_gyro = 上次角度 + 角速度 × dt（平滑，但会慢慢漂）

融合    ： angle = α × angle_gyro + (1-α) × angle_acc     α = 0.98
```

| 项目 | 数值 / 说明 |
|---|---|
| α | `0.98`（`Inc/attitude.h` 的 `ATTITUDE_ALPHA`） |
| 采样周期 dt | 10 ms，且**实测**两次采样的时间差，不写死，卡顿也不会积分错 |
| 等效时间常数 | ≈ 0.49 s（加速度计约 0.5 秒把陀螺的漂移纠回来） |
| 阶跃响应 | 0 → 30°：0.5 s 到 19.3°，1 s 到 26.1°，2 s 到 29.5° |
| 陀螺零偏 2°/s | 稳态误差约 **1.0°**（可接受；要更准可加开机零偏校准） |
| 加速度计抖动 ±3° | 滤波后抖动降到原来的 **约 9%**（1.79° → 0.17°） |

角度公式（MPU6050 教程里的标准写法）：

```
roll  = atan2(ay, az)                      /* 绕 X 轴，正 = 前端抬起 */
pitch = atan2(-ax, √(ay² + az²))           /* 绕 Y 轴，正 = 右侧下沉 */
```

球的位置：`x = 32 + pitch × 0.42`，`y = 32 - roll × 0.42`（屏幕 y 轴向下，所以取负）。

> 模块贴装方向不同会导致“左右/上下”对调或反向：这时改 `Inc/main.h` 里的
> `APP_BALL_SWAP_XY` / `APP_BALL_INVERT_X` / `APP_BALL_INVERT_Y` 三个宏即可，不用动算法。

### 1.3 故障诊断页（只在传感器掉线时出现）

正常运行时屏幕上只有小球。若 MPU6050 不应答，程序会切到诊断页（方便查线），每秒重试：

```
  MPU6050 NOT FOUND     ← 反白标题
WHY: NO ACK 0X68/0X69   ← 失败原因
I2C1 PB6=SCL PB7=SDA
SCAN: 3C                ← 总线上实际应答的地址（3C 就是 OLED 自己）
CHECK AD0 -> GND
CHECK SDA/SCL/VCC
GND MUST BE COMMON
RETRY EVERY 1S
```

把 `Inc/main.h` 里的 `APP_SHOW_FAULT_PAGE` 改成 **0**，掉线时就只清屏、什么也不显示
（严格做到“只显示小球”，但代价是掉线时看不出原因）。

`WHY` 行有四种取值，直接对应四种故障：

| 显示 | 含义 | 处理 |
|---|---|---|
| `WHY: NO ACK 0X68/0X69` | 两个地址都没人应答，芯片不在总线上 | 查供电（含 GND 共地）、SDA/SCL 是否接反/虚接 |
| `WHY: ID 0Xxx UNKNOWN` | 有人应答但 WHO_AM_I 不是 MPU6xxx 系列 | 说明 0x68/0x69 上是别的器件（如 DS3231），或芯片型号不符 |
| `WHY: CONFIG FAILED` | 应答正常，但写配置寄存器时 NACK/超时 | 多为供电不稳或劣质模块，换模块/加滤波电容 |
| `WHY: READ FAILED` | 配置正常，之后读数据失败 | 检查总线干扰、降低 `APP_I2C_CLOCK_HZ` |

`SCAN` 行是关键：只出现 `3C` 表示总线上只有 OLED；出现 `3C 68` 表示传感器在、只是初始化失败；
`NONE FOUND` 连 OLED 都不见了（此时屏幕上不可能有字，属于异常情况）。

### 1.4 中央悬浮窗（状态变化时）

每次“系统状态”改变，屏幕正中会弹出一个带白框的窗口，显示 1 秒后自动消失，两个小球重新出现：

```
        ┌──────────────────────────┐
        │          POWER           │   ← 标题
        │          ON              │   ← 内容
        └──────────────────────────┘
```

| 触发 | 弹窗内容 |
|---|---|
| 按总开关键 | `POWER` / `ON` 或 `OFF` |
| 按模式键 | `MODE` / `AUTO` 或 `MANUAL` |
| 手动模式下按摇杆下压 | `SOURCE` / `JOYSTICK` 或 `GYRO` |

- 弹窗只在**双球界面**出现；MPU6050 掉线显示故障页时不弹（那页本来就占满全屏）；
- 弹窗期间不画球（避免球和框互相擦除），消失后两个球整块重画一次；
- 显示时长由 `Inc/main.h` 的 `APP_TOAST_MS`（默认 1000ms）控制。

---

## 2. 连线方法

### 2.1 I2C 总线（MPU6050 与 OLED 并联到同一路 I2C1）

| STM32F103C8T6 | 接到 | 说明 |
|---|---|---|
| **PB6** | MPU6050 `SCL` **和** OLED `SCL` | I2C1_SCL，默认引脚，无需重映射 |
| **PB7** | MPU6050 `SDA` **和** OLED `SDA` | I2C1_SDA，默认引脚 |
| **3.3V** | MPU6050 `VCC`、OLED `VCC` | 两个模块都用 3.3 V（见下方注意） |
| **GND** | MPU6050 `GND`、OLED `GND`、ST-Link `GND` | 必须共地 |

两块模块挂在同一对 SDA/SCL 上**不会冲突**，因为从机地址不同：

| 器件 | 7 位地址 | 说明 |
|---|---|---|
| SSD1306 | `0x3C`（或 `0x3D`） | 程序先试 0x3C，失败再试 0x3D |
| MPU6050 | `0x68`（或 `0x69`） | AD0 接 GND = 0x68，AD0 接 VCC = 0x69，程序两个都试 |

> MPU6050 模块（GY-521）的 `AD0` 请接 **GND**（默认 0x68）；`INT`、`XDA`、`XCL` 不用接。

### 2.2 摇杆（ADC1，PA0 / PA1）

| 摇杆模块（KY-023 等） | 接到 | 说明 |
|---|---|---|
| `VCC`（丝印可能是 `+5V`） | **3.3V** | **必须 3.3 V**！PA0/PA1 是模拟脚，不耐 5 V |
| `GND` | GND | 与主板共地 |
| `VRx` | **PA0** | ADC1_IN0，控制球左右 |
| `VRy` | **PA1** | ADC1_IN1，控制球上下 |
| `SW`（按键） | 不接 | 本工程没用按键 |

> 摇杆是**电位器分压**，输出 0~VCC 的模拟电压；用 3.3 V 供电时，中点约 1.65 V，
> 正好对应 ADC 的 2048（映射后是 0/+1）。
> 千万不要接到 5 V：PA0/PA1 没有 5 V 保护，会损坏芯片。

**为什么丝印写着 `+5V` 却要接 3.3 V？**

KY-023 这类模块里只有两个电位器和一个按键，**没有芯片、没有稳压器**，
`+5V` 只是 Arduino 教程沿用的叫法。电位器是分压器：接 3.3 V 就输出 0~3.3 V，
正好是 ADC 的满量程；接 5 V 就输出 0~5 V，会超过 PA0/PA1 的额定电压而损坏引脚。
**摇杆的 VCC 必须和板子的 `3V3` 用同一路电源**——ADC 的量程参考就是 VDDA，
同一路供电时是“比例式”测量，即使电压略有偏差，0~4095 的映射依然正确。

**电压前提（务必先确认）**

| 板子 3V3 实测 | 后果 |
|---|---|
| 3.25 ~ 3.35 V | 正常 |
| **< 2.7 V** | **不要烧录**：Flash 编程要求 VDD ≥ 2.7 V，可能写坏 |
| **< 2.4 V** | **ADC 不达标**：VDDA 要求 ≥ 2.4 V，摇杆读数不可信 |

若 ST-Link 报的电压偏低，先用万用表量板子的 `3V3` 与 `GND`（ST-Link 的电压读数是它 TVCC 脚上的值，
TVCC 没接时会显示一个悬空假值）。

### 2.3 五个按键（PA2 ~ PA6）

接法统一：**按键一端接 GND，另一端接下面的引脚**（程序里开了内部上拉，按下读到低电平）。

| 按键 | 接到 | 功能 |
|---|---|---|
| 总开关 | **PA2** | 开 / 关（上电默认关闭） |
| 模式切换 | **PA3** | 自动 / 手动（自动 = 帧里 bit1 = 1） |
| 前进 | **PA4** | 按住 → fwd = +127，同时帧里 bit2 = 1 |
| 后退 | **PA5** | 按住 → fwd = -127，同时帧里 bit3 = 1 |
| 摇杆下压（SW） | **PA6** | 手动模式下切换数据源：摇杆 ↔ 陀螺仪 |

> 普通轻触按键即可（四脚或两脚都行）。不需要外部上拉/电容：程序内部上拉 + 30ms 软件消抖。

### 2.4 HC-05 蓝牙（USART1，115200 8N1）

| HC-05 | 接到 | 说明 |
|---|---|---|
| `VCC` | **5V** 或 3.3V | 常见 ZS-040 模块输入 3.6~6V（板载稳压）；若是 3.3V 版本就接 3.3V |
| `GND` | GND | 必须共地 |
| `TXD` | **PA10**（USART1_RX） | 模块发 → 单片机收 |
| `RXD` | **PA9**（USART1_TX） | 单片机发 → 模块收 |
| `EN / KEY` | 不接 | 只有进 AT 模式才需要接高电平 |

- 串口参数：**115200、8 数据位、1 停止位、无校验**（8-N-1），无硬件流控；
- 我们的 TX 是 3.3V 电平，模块的 RXD 能直接接受（**不要**把模块的 RXD 接 5V）；
- 模块与手机/接收端要先配对（默认 PIN `1234` 或 `0000`），配对成功后就是一条透明串口。

### 2.5 SWD 烧录/调试口（保留，不要占用）

| ST-Link | STM32F103C8T6 | 说明 |
|---|---|---|
| `SWDIO` | **PA13** | 代码中始终保持复用功能，不配置为 GPIO |
| `SWCLK` | **PA14** | 同上 |
| `GND` | GND | 必接 |
| `3.3V` | 3.3V（可选） | 用 ST-Link 供电时可接，注意别与外部电源冲突 |
| `NRST`（可选） | RST | 连接不稳定/需要“复位时连接”时接 |

板上 `BOOT0` 跳线保持 **0**（从 Flash 启动），`BOOT1` 任意。

### 2.6 引脚占用一览（无冲突）

| 引脚 | 用途 | 备注 |
|---|---|---|
| PB6 / PB7 | I2C1 SCL / SDA | 复用开漏，无需外部上拉（模块自带 4.7 k） |
| **PA0 / PA1** | **ADC1_IN0 / IN1（摇杆 X / Y）** | 模拟输入 |
| **PA2 ~ PA6** | **5 个按键** | 输入 + 内部上拉，按下为低 |
| **PA9 / PA10** | **USART1 TX / RX（HC-05）** | 115200 8N1 |
| PA13 / PA14 | SWDIO / SWCLK | 仅调试用，程序不碰 |
| PC13 | 板载 LED | 心跳指示，低电平点亮 |
| PB3 / PB4 / PA15 | **已释放** | `__HAL_AFIO_REMAP_SWJ_NOJTAG()` 只关 JTAG、保留 SWD，这三个 JTAG 专用脚可作普通 IO |

SPI1（PA5/6/7 已作按键）、其余 ADC 通道（PA7、PB0/PB1）、USART2/3 全部空闲。

### 2.7 电源注意

- **所有模块统一接 3.3 V**：GY-521、OLED 都带稳压/电平转换，3.3 V 直接可用；摇杆**只能** 3.3 V；
- 若 OLED 接 5 V，其板载上拉会把 SDA/SCL 拉到 5 V。PB6/PB7 在 F103 上是 5 V 容忍（FT）脚，通常能工作，
  但同一总线上的 MPU6050 也会看到 5 V 上拉，长期不建议；
- Blue Pill 的 3.3 V 由板上 LDO 提供，三个模块合计电流约 30 mA，可以直接从板子取电。

---

## 3. 编译

工程是 CMake + Ninja + arm-none-eabi-gcc（STM32Cube for VSCode 生成的结构）。

```powershell
# 若工具链不在 PATH，先加入（本机 STM32Cube 扩展自带的 14.3.1）
$env:PATH = "C:\Users\<you>\AppData\Local\stm32cube\bundles\gnu-tools-for-stm32\14.3.1+st.2\bin;" + $env:PATH

cmake --preset Debug
cmake --build --preset Debug          # 产物: build/Debug/stm32_control.elf/.hex/.bin
cmake --build --preset Release        # 优化版: 约 17.8 KB FLASH
```

在 VS Code 里直接用 STM32Cube 扩展的 **Build** 按钮也可以（等价于上面的 Debug 预设）。

编译产物：

| 文件 | 用途 |
|---|---|
| `build/Debug/stm32_control.elf` | 调试（GDB） |
| `build/Debug/stm32_control.hex` | ST-Link / CubeProgrammer 烧录 |
| `build/Debug/stm32_control.bin` | 其它工具烧录（起始地址 0x08000000） |

---

## 4. 烧录（SWD）

任选一种：

**A. 工程自带 `flash` 目标**（自动找 STM32CubeProgrammer CLI，用 SWD 连接、烧完复位运行）

```powershell
cmake --build --preset Debug --target flash
```

**B. STM32CubeProgrammer CLI 手动烧**

```powershell
STM32_Programmer_CLI.exe -c port=SWD reset=UR `
  -w build\Debug\stm32_control.hex -v -rst
```

**C. STM32CubeIDE / STM32CubeProgrammer 图形界面**：选 ST-LINK，Mode = **SWD**（不要选 JTAG），
下载 `.hex` 或 `.elf` 后勾选 “Run after programming”。

**D. OpenOCD**：`openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -c "program build/Debug/stm32_control.elf verify reset exit"`

> 若之前烧进去的固件把 SWD 关了导致连不上：把 `BOOT0` 接 1（或按住复位）后上电，用
> “Connect under reset” 连接，擦除后再改回 `BOOT0=0`。本工程自身**不会**关闭 SWD。

---

## 5. 代码结构

```
stm32_control/
├── Src/
│   ├── main.c                 主流程：时钟、SWD、I2C1、ADC、100 Hz 采样、两个小球（局部刷新）
│   ├── stm32f1xx_hal_msp.c    HAL_MspInit：AFIO 时钟 + SWJ_CFG=SWD-only + DBGMCU；I2C1 / ADC 引脚
│   ├── stm32f1xx_it.c         SysTick_Handler（HAL 1 ms 时基）
│   ├── system_stm32f1xx.c     CMSIS 系统初始化
│   ├── mpu6050.c              MPU6050：WHO_AM_I 校验、复位、DLPF/量程/采样率配置、14 字节突发读
│   ├── attitude.c             互补滤波：加速度计角度 + 陀螺仪角速度 → 稳定的 pitch/roll
│   ├── joystick.c             摇杆：ADC1 读 PA0/PA1，12 位原始值 → -127~128
│   ├── buttons.c              5 个按键：输入配置 + 30ms 消抖 + 边沿检测
│   ├── controls.c             遥控状态机：总开关/模式/数据源/按键 → fwd、turn、控制字节
│   ├── uart_link.c            USART1 初始化（115200 8N1）+ 阻塞发送
│   ├── toast.c                中央悬浮窗：白框 + 两行居中文字，1 秒后自动擦除
│   ├── ssd1306.c              SSD1306：初始化、1 KB 显存、画点/画圆/画框、局部刷屏
│   ├── ssd1306_font.c         5×7 ASCII 字模 0x20–0x5F（故障页和弹窗用，由 tools/gen_font.py 生成）
│   └── startup_stm32f103xx.S   中断向量表（CMSIS，弱定义 Default_Handler）
├── Inc/                       main.h / mpu6050.h / attitude.h / joystick.h / buttons.h /
│                              controls.h / uart_link.h / toast.h / ssd1306.h / …
├── Drivers/                   STM32F1 HAL v1.1.10 + CMSIS（取自官方 STM32Cube_FW_F1_V1.8.7）
├── tools/
│   ├── gen_font.py            生成字模表（改字形后重跑）
│   ├── preview_display.py     渲染双球 + 弹窗预览并校验边界
│   ├── check_protocol.py      用解析端的逻辑反向验证控制帧（帧头/校验/位定义/int8）
│   └── draw_i2c_timing.py     生成 doc/i2c_timing.png（讲解 I2C 时序用）
├── doc/display_preview.png    显示预览（7 种组合 + 3 个弹窗 + 故障页）
├── doc/i2c_timing.png         I2C 一帧写操作的时序图
└── CMakeLists.txt             源码、头文件、宏定义、hex/bin 生成、flash 目标
```

### 怎么读这份代码（源码已全部改为中文注释）

`Src/` 和 `Inc/` 里自己写的 12 个文件都是**逐行中文注释**，建议按数据流顺序读：

| 顺序 | 文件 | 先看什么 |
|---|---|---|
| 1 | `Src/main.c` | 文件头注释 → `main()` 的初始化顺序 → `while(1)` 里的 10 ms 节拍 |
| 2 | `Src/stm32f1xx_hal_msp.c` | SWD 怎么保住；`HAL_I2C_MspInit()`（PB6/PB7）；`HAL_ADC_MspInit()`（PA0/PA1 模拟输入） |
| 3 | `Src/mpu6050.c` | `WriteReg/ReadReg`（一个抽屉）→ `Init`（按顺序写配置）→ `ReadRaw`（一次读 14 字节） |
| 4 | `Src/attitude.c` | 两个角度公式 → 互补滤波那两行 → 为什么 dt 要实测 |
| 5 | `Src/joystick.c` | ADC 单次转换的流程 → `(raw >> 4) - 127` 怎么把 12 位变成 -127~128 |
| 6 | `Src/buttons.c` | 输入上拉 + 30ms 消抖 + "刚按下"边沿是怎么产生的 |
| 7 | `Src/controls.c` | 按键事件 → 状态切换 → 数据源换算 → 控制字节 → 打包成 6 字节帧 |
| 8 | `Src/uart_link.c` | USART1 的 8 个参数分别是什么（波特率/字长/停止位/校验…） |
| 9 | `Src/toast.c` | 弹窗怎么画（清区域 → 白框 → 两行居中 → 局部刷新） |
| 10 | `Src/main.c` 后半 | `App_TiltPosition` / `App_JoyPosition`（数值→像素）→ `App_DrawDot`（两球共用的局部刷新） |
| 11 | `Src/ssd1306.c` | `DrawPixel/ClearArea/DrawRect/DrawCircleFilled/UpdateArea` |
| 12 | `Inc/*.h` | 可调参数（α、采样周期、球半径、满量程、方向宏、波特率、发送周期） |

`Drivers/`（ST 官方 HAL）、`startup_stm32f103xx.S`、`syscall.c/sysmem.c` 属于"厂商/系统代码"，
保持原样没有翻译，一般不需要改。`ssd1306_font.c/h` 是脚本生成的，注释也由脚本输出。

### 关键实现点

**SWD 保留**（`stm32f1xx_hal_msp.c`）

```c
__HAL_RCC_AFIO_CLK_ENABLE();
__HAL_AFIO_REMAP_SWJ_NOJTAG();      /* SWJ_CFG=010：关 JTAG，SWD 照常可用 */
HAL_DBGMCU_EnableDBGSleepMode();    /* 低功耗下调试器不掉线 */
HAL_DBGMCU_EnableDBGStopMode();
HAL_DBGMCU_EnableDBGStandbyMode();
```

**I2C1 波形**：PB6/PB7 配成 `GPIO_MODE_AF_OD`（复用开漏），400 kHz；总线上有两条 4.7 k 上拉
（两块模块各一条，并联约 2.35 k），Fast Mode 上升沿满足要求。

**互补滤波**（`Src/attitude.c`）

```c
roll_acc  = atan2f(ay, az) * 57.3f;                    /* 加速度计：静态准 */
pitch_acc = atan2f(-ax, sqrtf(ay*ay + az*az)) * 57.3f;

angle = 0.98f * (angle + gyro_rate * dt) + 0.02f * acc_angle;   /* 融合 */
```

`dt` 用 `HAL_GetTick()` 实测两次采样的间隔，而不是写死 10 ms——某帧被刷屏拖慢时，
陀螺积分依然正确。

**小球位置（左：姿态）**（`Src/main.c` 的 `App_TiltPosition`）

```c
x = 32 + pitch * (25.0f / 60.0f);    /* 右倾 → 球向右 */
y = 32 - roll  * (25.0f / 60.0f);    /* 前抬 → 球向上（屏幕 y 向下，所以取负） */
```

偏移被夹在 ±25 px，所以球心永远在 7~57、球体在 1~63，**不会出界**。

**小球位置（右：摇杆）**（`Src/main.c` 的 `App_JoyPosition`）

```c
x = 96 + jx * (25.0f / 128.0f);      /* 摇杆向右 → 球向右 */
y = 32 + jy * (25.0f / 128.0f);      /* 摇杆向下 → 球向下（同向） */
```

右球心被夹在 71~121，球体 65~127，**永远不越过中线、不会被右边缘切掉**。

**摇杆 ADC**（`Src/joystick.c`）

- ADC1 时钟 = APB2/6 = **12 MHz**（F103 要求 ADCCLK ≤ 14 MHz）；
- 单通道、单次转换、软件触发、12 位右对齐，采样时间 71.5 个 ADC 时钟；
- 每次读两路：切通道 → 启动 → 轮询 → 取值 → 停止，一次约 7 µs，两路十几 µs；
- 上电时调用一次 `HAL_ADCEx_Calibration_Start()` 做自校准，减小两路零点的差异。

**局部刷新**（`Src/ssd1306.c` 的 `UpdateArea`）

只把"旧球位置 + 新球位置"的外接矩形推给屏幕：一般 2~3 页 × 十几列 ≈ 几十字节，
一帧约 1 ms（400 kHz），100 Hz 下 I2C 占用只有约 10%；球不动时**一个字节都不发**。
左右两块区域互不重叠，**各自刷新不会擦掉对方**。

**SSD1306 写入方式**：`HAL_I2C_Mem_Write(..., MemAddress=0x00/0x40, I2C_MEMADD_SIZE_8BIT, ...)`，
其中 `0x00` 是“后面全是命令”，`0x40` 是“后面全是显存数据”。

**MPU6050 读取**：一次突发读 `0x3B` 起 14 字节（AX/AY/AZ/TEMP/GX/GY/GZ），保证 7 个值属于同一次采样。

**控制帧**（`Src/controls.c` 的 `Controls_BuildFrame`）

```
┌──────┬───────┬───────┬───────┬──────────┬──────┐
│ 0xA5 │ ctrl  │  fwd  │ turn  │ checksum │ 0x5A │
└──────┴───────┴───────┴───────┴──────────┴──────┘
   帧头   控制位   int8    int8    (ctrl+fwd+turn)&0xFF   帧尾
```

| ctrl 位 | 含义 | 谁改它 |
|---|---|---|
| bit0 | 总开关（1 = 开） | 总开关键 |
| bit1 | 模式（0 = 手动，1 = 自动） | 模式键 |
| bit2 | 前进脉冲 | 按住前进键 |
| bit3 | 后退脉冲 | 按住后退键 |

`fwd` / `turn` 是 **int8（-127 ~ 127）**，中间为 0。解析端会把它们再除以 4 得到目标速度，
并且**只在“总开关打开 + 手动模式”时**才把它们换算成左右轮速度——这与本工程发送的位完全一致。

按键逻辑（`Src/controls.c`）：

- 总开关键：`power` 取反；关闭时 `fwd = turn = 0`；
- 模式键：`auto_mode` 取反；自动模式下也发 0（解析端本来就不执行手动指令）；
- 前进/后退键：**按住**时把 `fwd` 覆盖成 ±127（两个同时按 = 0），同时置 bit2/bit3；
- 摇杆下压：只在手动模式下有效，切换数据源：
  - 摇杆模式：`fwd = -摇杆Y`、`turn = 摇杆X`（带 ±5 死区）
  - 陀螺仪模式：`fwd = -roll × (127/30°)`、`turn = +pitch × (127/30°)`，超过 30° 限幅到 ±127
  - 陀螺仪掉线时强制发 0（防止用旧角度继续开车）

**可调参数**（`Inc/main.h` / `Inc/attitude.h` / `Inc/controls.h`）：

| 宏 | 默认 | 作用 |
|---|---|---|
| `APP_SAMPLE_PERIOD_MS` | 10 | 采样/滤波/刷新周期（越小越顺滑，I2C 越忙） |
| `APP_BALL_RADIUS` | 6 | 两个球的半径（像素） |
| `APP_BALL_FULL_SCALE_DEG` | 60.0 | 倾斜多少度时左球贴到边界 |
| `ATTITUDE_ALPHA` | 0.98 | 互补滤波系数（大=更平滑、纠偏慢；小=更跟手、更抖） |
| `APP_BALL_SWAP_XY` / `_INVERT_X` / `_INVERT_Y` | 0 | 模块贴装方向不同时纠正左球方向 |
| `APP_JOY_VALUE_MAX` | 128 | 摇杆满量程（映射范围 -127~128） |
| `APP_JOY_INVERT_X` / `_INVERT_Y` | 0 | 摇杆左右/上下反了时改这两个 |
| `APP_SHOW_FAULT_PAGE` | 1 | MPU 掉线时是否显示诊断页（0 = 只清屏） |
| `APP_UART_BAUDRATE` | 115200 | HC-05 波特率（必须和模块一致） |
| `APP_TX_PERIOD_MS` | 20 | 控制帧发送周期（50Hz） |
| `APP_TOAST_MS` | 1000 | 悬浮窗显示时长 |
| `CTRL_JOY_DEADZONE` | 5 | 摇杆死区（`Src/controls.c`） |
| `CTRL_ANGLE_FULL_DEG` | 30.0 | 陀螺仪模式多少度算满速 |

---

## 6. 常见问题排查

| 现象 | 原因 / 处理 |
|---|---|
| 屏幕全黑，LED 5 Hz 快闪 | OLED 没被识别：查 VCC/GND、SDA/SCL 是否接反、地址是 0x3C 还是 0x3D |
| 屏幕切到 `MPU6050 NOT FOUND` 诊断页 | 看 `WHY` 与 `SCAN` 两行，按 1.3 节的表逐条排查；程序每秒重试 |
| 屏幕全黑但 LED 是慢闪 | 传感器正常，但你把 `APP_SHOW_FAULT_PAGE` 设成 0 且它掉线了；或 OLED 亮度/接线问题 |
| 球一直在正中不动 | 1) 板子本来就平放；2) 传感器没真正更新数据 → 看是否停在诊断页 |
| 球的方向反了 / 左右与上下颠倒 | 改 `APP_BALL_SWAP_XY`、`APP_BALL_INVERT_X`、`APP_BALL_INVERT_Y`（0/1 试一下） |
| 球抖得厉害 | `ATTITUDE_ALPHA` 调大（0.99），或把 `APP_I2C_CLOCK_HZ` 降到 100000 |
| 球反应迟钝 / 跟不上 | `ATTITUDE_ALPHA` 调小（0.95），或把 `APP_SAMPLE_PERIOD_MS` 调到 5 |
| 球撞到边界后不动 | 正常：超过 `APP_BALL_FULL_SCALE_DEG`（默认 60°）就贴边 |
| 右球一直在正中不动 | 摇杆没接好：查 PA0/PA1、VCC（必须 3.3 V）、GND；用万用表量 VRx/VRy 对 GND 的电压，推摇杆时应随之变化 |
| 右球方向反了 | 改 `APP_JOY_INVERT_X` / `APP_JOY_INVERT_Y`（0/1 试一下） |
| 右球不居中 / 一端到不了边 | 摇杆电位器本身有公差；可调 `APP_JOY` 的偏移或换一个模块（不影响功能） |
| 摇杆推到底但球没到边 | 正常：球心被限制在 ±25 px（`APP_JOY_MAX_OFFSET`），球体贴到边界即停 |
| 接收端完全没反应 | 1) HC-05 的 TX/RX 是否交叉（PA9→模块RXD、PA10←模块TXD）；2) 波特率是否 115200；3) 蓝牙是否已配对；4) 总开关是否打开（默认关闭，要按一下）；5) 是否在手动模式 |
| 按键没反应 | 按键另一端是否接 **GND**、是否接在 PA2~PA6、共地；用万用表量按下时该脚对 GND 是否通 |
| 按摇杆下压没反应 | 设计如此：**只在手动模式**下才切换数据源；自动模式下按它无效 |
| 状态变了但没弹窗 | 弹窗只在双球界面显示；MPU6050 掉线（故障页）时不弹；确认 `APP_TOAST_MS` 不是 0 |
| 车往反方向跑 | 摇杆方向改 `APP_JOY_INVERT_X/Y`；陀螺仪方向改 `APP_BALL_INVERT_X/Y`；或检查电机接线 |
| 屏幕有内容但花屏/错位 | 多半是 I2C 速率偏高或线太长：把 `APP_I2C_CLOCK_HZ` 改成 100000 |
| 右边少了 2 列像素、整体左移 | 屏是 1.3 寸的 **SH1106**（常被当 SSD1306 卖）：把每页起始列改成 `0x02`（`setup[1] = 0x02`），或按商家给的 SH1106 初始化序列调整 |
| ST-Link 连不上 | 选 SWD 模式、共地、必要时 “Connect under reset”；确认 BOOT0=0 |

---

## 7. 修改显示 / 调参

| 想改什么 | 改哪里 |
|---|---|
| 球更大/更小 | `Inc/main.h` 的 `APP_BALL_RADIUS`（两个球一起变，球心范围代码自动算） |
| 更灵敏（小角度就贴边） | `APP_BALL_FULL_SCALE_DEG` 改成 30 |
| 更平滑 / 更跟手 | `Inc/attitude.h` 的 `ATTITUDE_ALPHA`（0.98 → 0.99 更平滑，0.95 更跟手） |
| 刷新更快 | `APP_SAMPLE_PERIOD_MS` 改成 5（200 Hz） |
| 左球左右/上下方向不对 | `APP_BALL_SWAP_XY` / `APP_BALL_INVERT_X` / `APP_BALL_INVERT_Y` |
| 右球左右/上下方向不对 | `APP_JOY_INVERT_X` / `APP_JOY_INVERT_Y` |
| 改蓝牙波特率 | `Inc/main.h` 的 `APP_UART_BAUDRATE`（模块也要改成一样，AT 模式 `AT+UART=...`） |
| 发送更密/更疏 | `APP_TX_PERIOD_MS`（20ms = 50Hz；改成 10 就是 100Hz） |
| 弹窗时间长短 | `APP_TOAST_MS` |
| 摇杆死区大小 | `Src/controls.c` 的 `CTRL_JOY_DEADZONE` |
| 陀螺仪灵敏度 | `Src/controls.c` 的 `CTRL_ANGLE_FULL_DEG`（越小越灵敏） |
| 换按键引脚 | `Inc/main.h` 的 `BTN_*_PIN`，**同时**改 `Src/buttons.c` 里的引脚表（顺序要和 `ButtonId` 一致） |
| 摇杆灵敏度（推多少就贴边） | `APP_JOY_VALUE_MAX` 改小（如 64）→ 更灵敏 |
| 掉线时不要诊断页 | `APP_SHOW_FAULT_PAGE` 改成 0 |

改完重新编译并刷新预览：

```powershell
python tools/preview_display.py   # 重新渲染 doc/display_preview.png（会校验球不出界）
cmake --build --preset Debug      # 重新编译
```

字模只在故障页用；若要改字模/加字符：编辑 `tools/gen_font.py` 里的 ASCII 点阵，
再运行 `python tools/gen_font.py`。
