/**
  ******************************************************************************
  * @file    toast.c
  * @brief   中央悬浮窗：画边框 + 两行居中文字，1 秒后自动擦除
  ******************************************************************************
  */

#include "toast.h"
#include "main.h"       /* APP_TOAST_MS */
#include "ssd1306.h"

/* 弹窗范围（像素）：左右各留 8 像素，上下各留 12 像素 */
#define TOAST_X0        8U
#define TOAST_X1        119U
#define TOAST_Y0        12U
#define TOAST_Y1        47U

/* 两行文字放在第 2、4 页（也就是 y=16 和 y=32），中间自然留出一行空隙 */
#define TOAST_TITLE_PAGE  2U
#define TOAST_VALUE_PAGE  4U

/* 每个字符宽 6 像素（5×7 字模 + 1 像素间距） */
#define TOAST_CHAR_WIDTH  6U

static uint8_t  s_active = 0U;     /* 1 = 正在显示 */
static uint32_t s_deadline = 0U;   /* 到期时刻（HAL_GetTick 毫秒） */

/* 算字符串长度（不用 string.h，省得再引一个头文件） */
static uint8_t toast_strlen(const char *s)
{
  uint8_t n = 0U;

  if (s == NULL)
  {
    return 0U;
  }

  while ((s[n] != '\0') && (n < 21U))   /* 一行最多 21 个字符 */
  {
    n++;
  }

  return n;
}

/* 在指定页画一行水平居中的文字 */
static void toast_text_centered(uint8_t page, const char *s)
{
  uint8_t len = toast_strlen(s);
  uint8_t x = (uint8_t)((SSD1306_WIDTH - (len * TOAST_CHAR_WIDTH)) / 2U);

  SSD1306_WriteStringAt(x, page, s);
}

void Toast_Init(void)
{
  s_active = 0U;
  s_deadline = 0U;
}

void Toast_Show(const char *title, const char *value)
{
  /* 先把这一块清成黑的，盖住后面的小球 */
  SSD1306_ClearArea(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1);

  /* 画一圈白边框，看起来像"浮"在画面上 */
  SSD1306_DrawRect(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1, 1U);

  /* 两行文字居中 */
  toast_text_centered(TOAST_TITLE_PAGE, title);
  toast_text_centered(TOAST_VALUE_PAGE, value);

  /* 只刷新这一块，不整屏刷 */
  SSD1306_UpdateArea(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1);

  s_deadline = HAL_GetTick() + APP_TOAST_MS;
  s_active = 1U;
}

uint8_t Toast_IsActive(void)
{
  return s_active;
}

uint8_t Toast_Tick(void)
{
  if (s_active == 0U)
  {
    return 0U;
  }

  /* 用无符号相减再转有符号来比较，毫秒计数溢出也不会出错 */
  if ((int32_t)(HAL_GetTick() - s_deadline) < 0)
  {
    return 0U;
  }

  /* 到期：把弹窗区域清黑并刷新，让下面的画面空出来 */
  SSD1306_ClearArea(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1);
  SSD1306_UpdateArea(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1);

  s_active = 0U;
  return 1U;
}

void Toast_Cancel(void)
{
  s_active = 0U;   /* 不擦画面：调用者会用整屏重画覆盖掉 */
}
