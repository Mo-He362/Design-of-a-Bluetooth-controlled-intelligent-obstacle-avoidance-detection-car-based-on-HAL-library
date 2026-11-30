/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32F103C8T6 + MPU6050 + SSD1306：互补滤波姿态指示球
  *
  * 【这个程序现在做什么】
  *   1. 100Hz 读取 MPU6050 的加速度和陀螺仪原始数据；
  *   2. 用加速度计算 pitch/roll，用陀螺仪算角速度，
  *      再用 α=0.98 的互补滤波融合成稳定的 pitch/roll；
  *   3. 屏幕左半边是一个 64x64 的"水平仪"：一个小球的位置表示当前倾斜角。
  *      板子平放时球在正中；向右倾斜球向右；前端抬起球向上。
  *      屏幕上**只画这个球**（没有文字、没有边框）。
  *   4. 传感器掉线时（异常状态）显示诊断页，方便查线；把 main.h 里的
  *      APP_SHOW_FAULT_PAGE 改成 0 就变成"只清屏，什么也不显示"。
  *
  * 【接线】（和之前一样，没有新增引脚）
  *   PB6 -> MPU6050 / SSD1306 的 SCL     PB7 -> SDA
  *   PA13 -> SWDIO，PA14 -> SWCLK（ST-Link 烧录）
  *   PC13 -> 板载 LED（正常慢闪 0.5s，掉线快闪 0.1s）
  ******************************************************************************
  */

#include "main.h"
#include "mpu6050.h"
#include "ssd1306.h"
#include "attitude.h"
#include "joystick.h"
#include "buttons.h"
#include "controls.h"
#include "uart_link.h"
#include "toast.h"

/* ============================== 私有变量 ================================== */

/* I2C1 的句柄：HAL 的 I2C 函数都要用它 */
I2C_HandleTypeDef hi2c1;

/* 当前系统主频（Hz）。本工程不再显示它，保留是为了调试时看一眼 */
static uint32_t s_sysclk_hz = 8000000U;

/* 设备在线标志：1 = 在线，0 = 离线（掉线会自动重连） */
static uint8_t s_oled_ok = 0U;
static uint8_t s_mpu_ok = 0U;

/* 最近一次读到的原始数据 */
static MPU6050_Raw s_sample;

/* 互补滤波器的状态（pitch / roll / 是否已初始化） */
static Attitude s_att;

/* ------------------------- 两个"小球"共用的小部件 ------------------------- */
/* 左半边画姿态球、右半边画摇杆球，逻辑完全一样：
   每个球记住自己的区域范围、中心、上次画在哪、有没有画过。 */
typedef struct
{
  uint8_t  area_x0;    /* 这块区域允许的最小 x（左球 0，右球 64） */
  uint8_t  area_x1;    /* 最大 x（左球 63，右球 127） */
  int16_t  center_x;   /* 区域中心的 x */
  int16_t  center_y;   /* 区域中心的 y */
  int16_t  last_x;     /* 上次画在哪个像素 */
  int16_t  last_y;
  uint8_t  drawn;      /* 0 = 还没画过（第一帧要整块清） */
} DotWidget;

static DotWidget s_tilt_dot = { 0U, 63U, 32, 32, 32, 32, 0U };   /* 左：姿态 */
static DotWidget s_joy_dot  = { 64U, 127U, 96, 32, 96, 32, 0U }; /* 右：摇杆 */

/* 最近一次读到的摇杆值（-127 ~ 128） */
static int16_t s_joy_x = 0;
static int16_t s_joy_y = 0;

/* 遥控器状态：总开关 / 模式 / 数据源 / 发送的前后左右值 */
static ControlState s_ctrl;

/* 屏幕当前模式：0 = 双球界面，1 = 故障页（0xFF = 未知，用来强制重画） */
static uint8_t s_screen_mode = 0xFFU;

#if (APP_SHOW_FAULT_PAGE != 0)
/* ------- 下面这些只在"显示故障诊断页"时才需要 ------- */
static uint8_t s_mpu_who = 0U;                     /* WHO_AM_I 读到的值 */
static uint8_t s_mpu_status = (uint8_t)MPU6050_ERROR_I2C;  /* 上次初始化结果 */
#define APP_SCAN_MAX 5U                            /* 扫描最多记 5 个地址 */
static uint8_t s_scan_addr[APP_SCAN_MAX];
static uint8_t s_scan_count = 0U;
#endif

/* ============================== 函数声明 ================================== */
/* C 语言要求"先声明后使用"，这些函数写在 main() 后面，所以先列一遍原型。 */
static void SystemClock_Config(void);            /* 配置 72MHz 时钟 */
static void MX_GPIO_Init(void);                  /* 配置 LED 引脚 */
static void MX_I2C1_Init(void);                  /* 配置 I2C1 外设 */
static void App_InitPeripherals(void);           /* 初始化屏幕、传感器、摇杆 */
static void App_TryInitMpu(void);                /* 尝试初始化传感器 */
static void App_UpdateScreen(void);              /* 决定这一帧画什么 */
static void App_ShowEvent(ControlEvent evt);     /* 状态变化 → 弹窗 */
static void App_ShowDots(void);                  /* 按当前状态画两个球 */
static void App_DrawDot(DotWidget *w, int16_t bx, int16_t by); /* 画一个球 */
static void App_TiltPosition(float roll_deg, float pitch_deg,
                             int16_t *bx, int16_t *by);   /* 角度 → 像素 */
static void App_JoyPosition(int16_t jx, int16_t jy,
                            int16_t *bx, int16_t *by);    /* 摇杆值 → 像素 */
static float App_ClampFloat(float v, float lo, float hi);
static int16_t App_MinI16(int16_t a, int16_t b);
static int16_t App_MaxI16(int16_t a, int16_t b);

#if (APP_SHOW_FAULT_PAGE != 0)
static void App_DrawMpuFaultUi(void);            /* 故障诊断页 */
static uint8_t App_ScanBus(uint8_t *addrs, uint8_t max_count);
static uint8_t App_Put(char *dst, uint8_t pos, const char *src);
static uint8_t App_PutHex2(char *dst, uint8_t pos, uint8_t value);
#endif

/* ============================== 程序入口 ================================== */
int main(void)
{
  HAL_Init();                 /* HAL 初始化 + 1ms 时基（SysTick） */
  SystemClock_Config();       /* 72MHz（晶振坏了自动退 64MHz） */
  MX_GPIO_Init();             /* LED 引脚 */
  MX_I2C1_Init();             /* PB6/PB7，400kHz */
  (void)Joystick_Init();      /* PA0/PA1 + ADC1（摇杆） */
  Buttons_Init();             /* PA2~PA6 五个按键 */
  UartLink_Init();            /* PA9/PA10，USART1 115200 8N1 */
  Toast_Init();               /* 中央悬浮窗 */
  Controls_Init(&s_ctrl);     /* 遥控状态：默认关机、手动、摇杆源 */

  Attitude_Reset(&s_att);     /* 滤波器先复位 */
  App_InitPeripherals();      /* 找屏幕、找传感器，画第一帧 */

  uint32_t last_sample = HAL_GetTick();      /* 上次采样时刻 */
  uint32_t last_retry = HAL_GetTick();       /* 上次重连传感器时刻 */
  uint32_t last_oled_retry = HAL_GetTick();  /* 上次重连屏幕时刻 */
  uint32_t last_led = HAL_GetTick();         /* 上次翻转 LED 时刻 */
  uint32_t last_tx = HAL_GetTick();          /* 上次发送控制帧时刻 */

  while (1)
  {
    uint32_t now = HAL_GetTick();

    /* ================= 10ms 节拍：采样 → 滤波 → 显示 ================= */
    if ((uint32_t)(now - last_sample) >= APP_SAMPLE_PERIOD_MS)
    {
      /* dt 用"实测的两次采样间隔"，而不是写死的 10ms：
         这样即使某次循环被拖慢，陀螺仪积分也不会算错。 */
      float dt = (float)((uint32_t)(now - last_sample)) / 1000.0f;

      last_sample = now;

      /* 兜底：第一次或长时间卡顿（>0.2s）时用标称周期，避免角度跳变 */
      if ((dt <= 0.0f) || (dt > 0.2f))
      {
        dt = (float)APP_SAMPLE_PERIOD_MS / 1000.0f;
      }

      /* ---- 读传感器 + 互补滤波 ---- */
      if (s_mpu_ok != 0U)
      {
        if (MPU6050_ReadRaw(&s_sample) != MPU6050_OK)
        {
          s_mpu_ok = 0U;            /* 读失败 → 标记离线，下轮去重连 */
        }
        else
        {
          Attitude_Update(&s_att, &s_sample, dt);   /* 互补滤波核心 */
        }
      }
      else if ((uint32_t)(now - last_retry) >= 1000U)  /* 离线时每秒重试 */
      {
        last_retry = now;
        App_TryInitMpu();

        if (s_mpu_ok != 0U)
        {
          /* 重新上线后，让滤波器用当前加速度计角度重新起步，
             避免拿离线前的旧角度继续积分 */
          Attitude_Reset(&s_att);
        }
      }

      /* ---- 读摇杆（两路 ADC，约十几微秒）---- */
      {
        int16_t jx = 0;
        int16_t jy = 0;

        if (Joystick_Read(&jx, &jy) == 0U)
        {
          s_joy_x = jx;
          s_joy_y = jy;
        }
      }

      /* ---- 按键消抖（每 10ms 采一次）---- */
      Buttons_Update();

      /* ---- 遥控状态机：按键事件 + 计算要发送的 fwd/turn ---- */
      {
        ControlEvent evt = Controls_Update(&s_ctrl, &s_att, s_mpu_ok,
                                           s_joy_x, s_joy_y);

        if (evt != CTRL_EVT_NONE)
        {
          App_ShowEvent(evt);   /* 状态变了 → 中央弹窗 */
        }
      }

      /* ---- 50Hz 发送控制帧给 HC-05 ---- */
      if ((uint32_t)(now - last_tx) >= APP_TX_PERIOD_MS)
      {
        uint8_t frame[CONTROLS_FRAME_LEN];

        last_tx = now;
        Controls_BuildFrame(&s_ctrl, frame);
        (void)UartLink_Send(frame, CONTROLS_FRAME_LEN);
      }

      /* ---- 刷新屏幕 ---- */
      if (s_oled_ok != 0U)
      {
        /* 弹窗到时间就自己擦掉，并让两个球重画一次 */
        if (Toast_Tick() != 0U)
        {
          s_tilt_dot.drawn = 0U;
          s_joy_dot.drawn = 0U;
        }

        App_UpdateScreen();

        if (SSD1306_GetLastError() != (uint8_t)SSD1306_OK)
        {
          s_oled_ok = 0U;           /* 屏幕掉了 → 每秒重试 */
        }
      }
      else if ((uint32_t)(now - last_oled_retry) >= 1000U)
      {
        last_oled_retry = now;

        if (SSD1306_Init(&hi2c1, APP_OLED_ADDR_PRIMARY) != SSD1306_OK)
        {
          (void)SSD1306_Init(&hi2c1, APP_OLED_ADDR_ALT);
        }
        s_oled_ok = (SSD1306_GetLastError() == (uint8_t)SSD1306_OK) ? 1U : 0U;

        if (s_oled_ok != 0U)
        {
          /* 屏幕重新初始化过，显存内容不可信 → 强制两个球都重画，
             并作废可能还在计时的弹窗（否则它会挡住球的绘制） */
          s_screen_mode = 0xFFU;
          s_tilt_dot.drawn = 0U;
          s_joy_dot.drawn = 0U;
          Toast_Cancel();
        }
      }
    }

    /* ================= LED 心跳 =================
       正常：500ms 翻转一次（慢闪）；掉线：100ms 翻转一次（快闪）。 */
    if ((uint32_t)(now - last_led) >= ((s_mpu_ok != 0U) ? 500U : 100U))
    {
      last_led = now;
      HAL_GPIO_TogglePin(LED_GPIO_PORT, LED_PIN);
    }

    HAL_Delay(1U);   /* 每圈睡 1ms，不空转 */
  }
}

/* ============================== 初始化 ==================================== */

static void App_InitPeripherals(void)
{
  /* ---- 屏幕：先试 0x3C，不行再试 0x3D ---- */
  if (SSD1306_Init(&hi2c1, APP_OLED_ADDR_PRIMARY) != SSD1306_OK)
  {
    (void)SSD1306_Init(&hi2c1, APP_OLED_ADDR_ALT);
  }
  s_oled_ok = (SSD1306_GetLastError() == (uint8_t)SSD1306_OK) ? 1U : 0U;

  /* ---- 传感器：0x68 / 0x69 都试 ---- */
  App_TryInitMpu();

  /* ---- 先把第一帧画出来 ---- */
  if (s_oled_ok != 0U)
  {
    App_UpdateScreen();
  }
}

/**
  * @brief  尝试初始化 MPU6050（0x68 再 0x69），失败时记录原因并扫描总线
  */
static void App_TryInitMpu(void)
{
  MPU6050_Status st = MPU6050_Init(&hi2c1, APP_MPU_ADDR_AD0_LOW);

  if (st != MPU6050_OK)
  {
    st = MPU6050_Init(&hi2c1, APP_MPU_ADDR_AD0_HIGH);
  }

#if (APP_SHOW_FAULT_PAGE != 0)
  /* 记录失败原因，诊断页要用 */
  s_mpu_status = (uint8_t)st;
  s_mpu_who = MPU6050_GetDeviceId();
#endif

  if (st == MPU6050_OK)
  {
    s_mpu_ok = 1U;
    (void)MPU6050_ReadRaw(&s_sample);   /* 先读一次，免得第一帧是 0 */
  }
  else
  {
    s_mpu_ok = 0U;

#if (APP_SHOW_FAULT_PAGE != 0)
    /* 扫描整条总线，把"谁在应答"记下来，诊断页会显示 */
    s_scan_count = App_ScanBus(s_scan_addr, APP_SCAN_MAX);
#endif
  }
}

/* ============================== 小球显示 ================================== */
/* 左半边：姿态球（角度 → 位置）
   右半边：摇杆球（ADC 值 → 位置）
   两个球用同一个 App_DrawDot() 绘制，逻辑完全一样，只是"区域"和"数据来源"不同。 */

/**
  * @brief  把姿态角换算成球心像素坐标（左半边）
  * @param  roll_deg  横滚角（绕 X 轴，正 = 前端抬起）→ 控制上下
  * @param  pitch_deg 俯仰角（绕 Y 轴，正 = 右侧下沉）→ 控制左右
  * @note   屏幕坐标的 y 轴是向下的，所以 roll 为正（前端抬起）时 y 要减小
  */
static void App_TiltPosition(float roll_deg, float pitch_deg,
                             int16_t *bx, int16_t *by)
{
  /* 先按"左右 = pitch，上下 = roll"分配 */
  float angle_x = pitch_deg;   /* 左右方向 */
  float angle_y = roll_deg;    /* 上下方向 */
  float px_per_deg;
  float dx, dy;

#if (APP_BALL_SWAP_XY != 0)
  /* 模块贴装方向不同时，左右/上下对调 */
  {
    float tmp = angle_x;
    angle_x = angle_y;
    angle_y = tmp;
  }
#endif

#if (APP_BALL_INVERT_X != 0)
  angle_x = -angle_x;
#endif

#if (APP_BALL_INVERT_Y != 0)
  angle_y = -angle_y;
#endif

  /* 每 1° 对应多少像素：满量程 60° 时正好用满 25 像素 */
  px_per_deg = (float)APP_BALL_MAX_OFFSET / APP_BALL_FULL_SCALE_DEG;

  dx = angle_x * px_per_deg;
  dy = -angle_y * px_per_deg;      /* y 向下为正，所以取负 */

  /* 限位：超过满量程就贴边，保证球不会跑出 64x64 区域 */
  dx = App_ClampFloat(dx, -(float)APP_BALL_MAX_OFFSET, (float)APP_BALL_MAX_OFFSET);
  dy = App_ClampFloat(dy, -(float)APP_BALL_MAX_OFFSET, (float)APP_BALL_MAX_OFFSET);

  /* 先对"偏移量"四舍五入，再加中心坐标。
     注意顺序：如果先加中心再转 int，负数的小数部分会被截断成更小的整数
     （例如 -1.2 会变成 -2），球就会偏一格。 */
  {
    int16_t offset_x = (int16_t)((dx >= 0.0f) ? (dx + 0.5f) : (dx - 0.5f));
    int16_t offset_y = (int16_t)((dy >= 0.0f) ? (dy + 0.5f) : (dy - 0.5f));

    *bx = (int16_t)(APP_BALL_CENTER + offset_x);
    *by = (int16_t)(APP_BALL_CENTER + offset_y);
  }
}

/**
  * @brief  把摇杆值（-127 ~ 128）换算成球心像素坐标（右半边）
  * @param  jx  X 轴（正 = 摇杆向右）
  * @param  jy  Y 轴（正 = 摇杆向下，具体取决于模块方向，可用宏反一下）
  * @note   屏幕 y 轴向下，所以 jy 为正（向下推）时球也向下 → dy 取正
  */
static void App_JoyPosition(int16_t jx, int16_t jy,
                            int16_t *bx, int16_t *by)
{
  float value_x = (float)jx;
  float value_y = (float)jy;
  float px_per_unit;
  float dx, dy;

#if (APP_JOY_INVERT_X != 0)
  value_x = -value_x;          /* 左右反了就把它改成 1 */
#endif

#if (APP_JOY_INVERT_Y != 0)
  value_y = -value_y;          /* 上下反了就把它改成 1 */
#endif

  /* 每 1 个单位对应多少像素：满量程 128 时正好用满 25 像素 */
  px_per_unit = (float)APP_JOY_MAX_OFFSET / (float)APP_JOY_VALUE_MAX;

  dx = value_x * px_per_unit;
  dy = value_y * px_per_unit;  /* 摇杆往下 → 球往下，正好同向 */

  /* 限位：保证球不跑出右半边 64x64 */
  dx = App_ClampFloat(dx, -(float)APP_JOY_MAX_OFFSET, (float)APP_JOY_MAX_OFFSET);
  dy = App_ClampFloat(dy, -(float)APP_JOY_MAX_OFFSET, (float)APP_JOY_MAX_OFFSET);

  {
    int16_t offset_x = (int16_t)((dx >= 0.0f) ? (dx + 0.5f) : (dx - 0.5f));
    int16_t offset_y = (int16_t)((dy >= 0.0f) ? (dy + 0.5f) : (dy - 0.5f));

    *bx = (int16_t)(APP_JOY_CENTER_X + offset_x);
    *by = (int16_t)(APP_JOY_CENTER_Y + offset_y);
  }
}

/**
  * @brief  在球心 (bx,by) 画一个球；只刷新"旧球 + 新球"这一小块
  * @param  w 这个小球所属的区域（左半边或右半边）
  * @note   球没动就直接返回，完全不占用 I2C 总线；两块区域互不重叠，
  *         所以两边的刷新不会互相擦掉
  */
static void App_DrawDot(DotWidget *w, int16_t bx, int16_t by)
{
  int16_t x0, y0, x1, y1;

  /* 位置没变 → 不用重画 */
  if ((w->drawn != 0U) && (bx == w->last_x) && (by == w->last_y))
  {
    return;
  }

  if (w->drawn == 0U)
  {
    /* 第一帧：只清自己这半边的 64x64，然后整块刷一次 */
    SSD1306_ClearArea(w->area_x0, 0U, w->area_x1,
                      (uint8_t)(SSD1306_HEIGHT - 1U));
    SSD1306_DrawCircleFilled(bx, by, APP_BALL_RADIUS);
    SSD1306_UpdateArea(w->area_x0, 0U, w->area_x1,
                       (uint8_t)(SSD1306_HEIGHT - 1U));
    w->drawn = 1U;
  }
  else
  {
    /* 局部刷新：把"旧球 + 新球"的并集矩形清掉再重画。
       这样既擦掉了残影，又只发送很少的字节（一般几十字节）。 */
    x0 = (int16_t)(App_MinI16(w->last_x, bx) - APP_BALL_RADIUS);
    y0 = (int16_t)(App_MinI16(w->last_y, by) - APP_BALL_RADIUS);
    x1 = (int16_t)(App_MaxI16(w->last_x, bx) + APP_BALL_RADIUS);
    y1 = (int16_t)(App_MaxI16(w->last_y, by) + APP_BALL_RADIUS);

    /* 夹在自己的区域里，绝不越过中线 */
    if (x0 < (int16_t)w->area_x0)
    {
      x0 = (int16_t)w->area_x0;
    }
    if (y0 < 0)
    {
      y0 = 0;
    }
    if (x1 > (int16_t)w->area_x1)
    {
      x1 = (int16_t)w->area_x1;
    }
    if (y1 > (int16_t)(SSD1306_HEIGHT - 1U))
    {
      y1 = (int16_t)(SSD1306_HEIGHT - 1U);
    }

    SSD1306_ClearArea((uint8_t)x0, (uint8_t)y0, (uint8_t)x1, (uint8_t)y1);
    SSD1306_DrawCircleFilled(bx, by, APP_BALL_RADIUS);
    SSD1306_UpdateArea((uint8_t)x0, (uint8_t)y0, (uint8_t)x1, (uint8_t)y1);
  }

  w->last_x = bx;
  w->last_y = by;
}

/* 按当前角度/摇杆值画出两个小球 */
static void App_ShowDots(void)
{
  int16_t bx;
  int16_t by;

  /* 左半边：姿态球 */
  App_TiltPosition(s_att.angle_roll_deg, s_att.angle_pitch_deg, &bx, &by);
  App_DrawDot(&s_tilt_dot, bx, by);

  /* 右半边：摇杆球 */
  App_JoyPosition(s_joy_x, s_joy_y, &bx, &by);
  App_DrawDot(&s_joy_dot, bx, by);
}

/**
  * @brief  系统状态变化时，在屏幕中央弹一个 1 秒的悬浮窗
  * @note   故障页占满全屏时本来就没有"画面"可盖，所以直接不弹
  */
static void App_ShowEvent(ControlEvent evt)
{
  if ((s_oled_ok == 0U) || (s_mpu_ok == 0U))
  {
    return;
  }

  switch (evt)
  {
    case CTRL_EVT_POWER_ON:
      Toast_Show("POWER", "ON");
      break;
    case CTRL_EVT_POWER_OFF:
      Toast_Show("POWER", "OFF");
      break;
    case CTRL_EVT_MODE_AUTO:
      Toast_Show("MODE", "AUTO");
      break;
    case CTRL_EVT_MODE_MANUAL:
      Toast_Show("MODE", "MANUAL");
      break;
    case CTRL_EVT_SRC_JOYSTICK:
      Toast_Show("SOURCE", "JOYSTICK");
      break;
    case CTRL_EVT_SRC_GYRO:
      Toast_Show("SOURCE", "GYRO");
      break;
    default:
      break;
  }
}

/**
  * @brief  根据"传感器在不在线"决定画什么
  * @note   正常情况下只有两个小球；MPU6050 掉线时按 APP_SHOW_FAULT_PAGE
  *         显示诊断页或黑屏（摇杆不受影响，恢复后两个球都会重画）
  */
static void App_UpdateScreen(void)
{
  if (s_mpu_ok != 0U)
  {
    /* 从故障页切回双球界面：整屏清一次，避免残留文字 */
    if (s_screen_mode != 0U)
    {
      SSD1306_Fill(0U);
      SSD1306_UpdateArea(0U, 0U,
                         (uint8_t)(SSD1306_WIDTH - 1U),
                         (uint8_t)(SSD1306_HEIGHT - 1U));
      s_screen_mode = 0U;
      s_tilt_dot.drawn = 0U;
      s_joy_dot.drawn = 0U;
    }

    /* 弹窗期间先别画球：弹窗盖住中间，球画了也会被擦掉；
       弹窗消失后主循环会把 drawn 清 0，让两个球整块重画。 */
    if (Toast_IsActive() == 0U)
    {
      App_ShowDots();
    }
  }
  else
  {
    if (s_screen_mode != 1U)
    {
      Toast_Cancel();   /* 弹窗直接作废：下面整屏重画会覆盖它 */

#if (APP_SHOW_FAULT_PAGE != 0)
      App_DrawMpuFaultUi();
      SSD1306_UpdateScreen();
#else
      SSD1306_Fill(0U);
      SSD1306_UpdateArea(0U, 0U,
                         (uint8_t)(SSD1306_WIDTH - 1U),
                         (uint8_t)(SSD1306_HEIGHT - 1U));
#endif
      s_screen_mode = 1U;
      s_tilt_dot.drawn = 0U;
      s_joy_dot.drawn = 0U;
    }
  }
}

/* ---------------------------- 小工具函数 ---------------------------------- */

/* 把 v 限制在 [lo, hi] */
static float App_ClampFloat(float v, float lo, float hi)
{
  if (v < lo)
  {
    return lo;
  }
  if (v > hi)
  {
    return hi;
  }
  return v;
}

static int16_t App_MinI16(int16_t a, int16_t b)
{
  return (a < b) ? a : b;
}

static int16_t App_MaxI16(int16_t a, int16_t b)
{
  return (a > b) ? a : b;
}

/* ============================== 时钟与引脚 ================================ */

/**
  * @brief 8MHz 晶振 × 9 = 72MHz；晶振不起振时退到 HSI/2×16 = 64MHz
  */
static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};

  clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                  RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV2;   /* 36MHz，I2C1 在这条总线上 */
  clk.APB2CLKDivider = RCC_HCLK_DIV1;   /* 72MHz */

  /* ---- 方案 1：外部 8MHz 晶振 × 9 ---- */
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  osc.HSIState = RCC_HSI_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLMUL = RCC_PLL_MUL9;

  if ((HAL_RCC_OscConfig(&osc) == HAL_OK) &&
      (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) == HAL_OK))
  {
    s_sysclk_hz = HAL_RCC_GetSysClockFreq();
    return;
  }

  /* ---- 方案 2：内部 RC，8MHz/2×16 = 64MHz ---- */
  {
    RCC_OscInitTypeDef osc_hsi = {0};
    osc_hsi.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc_hsi.HSIState = RCC_HSI_ON;
    osc_hsi.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc_hsi.PLL.PLLState = RCC_PLL_ON;
    osc_hsi.PLL.PLLSource = RCC_PLLSOURCE_HSI_DIV2;
    osc_hsi.PLL.PLLMUL = RCC_PLL_MUL16;

    if (HAL_RCC_OscConfig(&osc_hsi) != HAL_OK)
    {
      Error_Handler();
    }
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK)
    {
      Error_Handler();
    }
  }

  s_sysclk_hz = HAL_RCC_GetSysClockFreq();
}

/* GPIO：只配 PC13 上的 LED；PA13/PA14 保持 SWD 功能不动 */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  HAL_GPIO_WritePin(LED_GPIO_PORT, LED_PIN, GPIO_PIN_SET);  /* 先关灯（低电平才亮） */

  gpio.Pin = LED_PIN;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_GPIO_PORT, &gpio);
}

/* I2C1：400kHz，7 位地址；引脚在 HAL_I2C_MspInit() 里配置 */
static void MX_I2C1_Init(void)
{
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = APP_I2C_CLOCK_HZ;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0U;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0U;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
}

/* ============================ 故障诊断页 ================================== */
#if (APP_SHOW_FAULT_PAGE != 0)

static void App_DrawMpuFaultUi(void)
{
  char line[24];
  uint8_t p;

  SSD1306_Fill(0U);

  /* 第 0 行：反白标题 */
  SSD1306_WriteStringAtInverse(0U, 0U, "  MPU6050 NOT FOUND   ");

  /* 第 1 行：失败原因 */
  p = 0U;
  if (s_mpu_who == 0U)
  {
    p = App_Put(line, p, "WHY: NO ACK 0X68/0X69");
  }
  else if (s_mpu_status == (uint8_t)MPU6050_ERROR_ID)
  {
    p = App_Put(line, p, "WHY: ID 0X");
    p = App_PutHex2(line, p, s_mpu_who);
    p = App_Put(line, p, " UNKNOWN");
  }
  else if (s_mpu_status == (uint8_t)MPU6050_OK)
  {
    p = App_Put(line, p, "WHY: READ FAILED");
  }
  else
  {
    p = App_Put(line, p, "WHY: CONFIG FAILED");
  }
  line[p] = '\0';
  SSD1306_WriteStringAt(0U, 1U, line);

  /* 第 2 行：实际使用的引脚 */
  SSD1306_WriteStringAt(0U, 2U, "I2C1 PB6=SCL PB7=SDA");

  /* 第 3 行：总线扫描结果（0x3C 就是 OLED 自己） */
  p = 0U;
  p = App_Put(line, p, "SCAN:");
  if (s_scan_count == 0U)
  {
    p = App_Put(line, p, " NONE FOUND");
  }
  else
  {
    for (uint8_t i = 0U; (i < s_scan_count) && (i < APP_SCAN_MAX); i++)
    {
      line[p] = ' ';
      p++;
      p = App_PutHex2(line, p, s_scan_addr[i]);
    }
  }
  line[p] = '\0';
  SSD1306_WriteStringAt(0U, 3U, line);

  /* 第 4~7 行：常见原因提示 */
  SSD1306_WriteStringAt(0U, 4U, "CHECK AD0 -> GND");
  SSD1306_WriteStringAt(0U, 5U, "CHECK SDA/SCL/VCC");
  SSD1306_WriteStringAt(0U, 6U, "GND MUST BE COMMON");
  SSD1306_WriteStringAt(0U, 7U, "RETRY EVERY 1S");
}

/* 探测 0x08~0x77，收集有应答的地址；返回找到的个数 */
static uint8_t App_ScanBus(uint8_t *addrs, uint8_t max_count)
{
  uint8_t found = 0U;

  for (uint16_t addr = 0x08U; addr <= 0x77U; addr++)
  {
    if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1U, 3U) == HAL_OK)
    {
      if (found < max_count)
      {
        addrs[found] = (uint8_t)addr;
      }
      found++;
    }
  }

  return found;
}

/* 把字符串追加到 dst 的第 pos 个位置，返回新的位置 */
static uint8_t App_Put(char *dst, uint8_t pos, const char *src)
{
  while (*src != '\0')
  {
    dst[pos] = *src;
    pos++;
    src++;
  }
  return pos;
}

/* 把 0~255 写成两位十六进制（0x68 → "68"） */
static uint8_t App_PutHex2(char *dst, uint8_t pos, uint8_t value)
{
  const char hex[] = "0123456789ABCDEF";

  dst[pos] = hex[(value >> 4) & 0x0FU];
  pos++;
  dst[pos] = hex[value & 0x0FU];
  pos++;
  return pos;
}

#endif /* APP_SHOW_FAULT_PAGE */

/* ============================== 错误处理 ================================== */
/* 关键初始化失败时：关中断 + LED 快闪（此时 HAL_Delay 已经不能用了） */
void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
    HAL_GPIO_TogglePin(LED_GPIO_PORT, LED_PIN);
    for (volatile uint32_t i = 0U; i < 400000U; i++)
    {
      __NOP();
    }
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  (void)file;
  (void)line;
  Error_Handler();
}
#endif
