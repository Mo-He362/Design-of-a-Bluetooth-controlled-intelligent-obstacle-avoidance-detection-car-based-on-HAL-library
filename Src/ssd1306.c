/**
  ******************************************************************************
  * @file    ssd1306.c
  * @brief   SSD1306 128x64 OLED 的 I2C 驱动（自带 1KB 显存）
  *
  * 【核心概念：屏幕不是"写字"，而是"填显存"】
  *   SSD1306 内部有一块 128x64 像素的黑白显示内存（GDDRAM）。
  *   本驱动在 RAM 里维护一个 1KB 的副本 s_buffer，所有画图都先画在副本上，
  *   画完整屏后再一次性推给屏幕——这样不会出现"画一半"的撕裂/闪烁。
  *
  * 【显存怎么排布】
  *   屏幕被横向切成 8 条"页(page)"，每页高 8 像素。
  *     s_buffer[page * 128 + x]  的一个字节 = 第 page 页、第 x 列 的 8 个竖像素
  *     字节的 bit0 = 这一页最上面的像素，bit7 = 最下面
  *   这和 SSD1306 内部 GDDRAM 的排列完全一样，所以刷屏时直接整字节搬运即可。
  ******************************************************************************
  */

#include "ssd1306.h"
#include "ssd1306_font.h"

/* ---- SSD1306 的"控制字节"：紧跟在从机地址后面的那个字节 ---- */
#define SSD1306_CTRL_COMMAND        0x00U   /* 后面跟的字节全是命令 */
#define SSD1306_CTRL_DATA           0x40U   /* 后面跟的字节全是像素数据 */

/* 发送命令时最多等 100ms，发一整页（128 字节）数据时最多等 250ms */
#define SSD1306_I2C_TIMEOUT_MS      100U
#define SSD1306_I2C_PAGE_TIMEOUT_MS 250U

/* ============================ 屏幕初始化命令表 ============================ */
/* 这些数值不是随便写的，全部来自 SSD1306 数据手册（每条后面注了含义）。
   上电后按顺序一次性发过去，屏幕就准备好了。 */
static const uint8_t SSD1306_InitSeq[] =
{
  0xAEU,              /* 关显示（配置期间先别让人看到花屏） */
  0xD5U, 0x80U,       /* 时钟分频 / 振荡频率 */
  0xA8U, 0x3FU,       /* 复用率 = 64（这块屏有 64 行） */
  0xD3U, 0x00U,       /* 显示偏移 = 0 */
  0x40U,              /* 起始行 = 0 */
  0x8DU, 0x14U,       /* 打开电荷泵（0.96 寸模块必须打开才有显示） */
  0x20U, 0x02U,       /* 寻址模式 = 页寻址（本驱动正是按页写的） */
  0xA1U,              /* 段重映射：列 127 映射到 SEG0（左右不反） */
  0xC8U,              /* COM 扫描方向反向（上下不反） */
  0xDAU, 0x12U,       /* COM 引脚硬件配置 */
  0x81U, 0xCFU,       /* 对比度（0xCF 偏亮，可自行调 0x00~0xFF） */
  0xD9U, 0xF1U,       /* 预充电周期 */
  0xDBU, 0x40U,       /* VCOMH 电压 */
  0xA4U,              /* 显示内容来自显存（不是全亮测试） */
  0xA6U,              /* 正常显示（0xA7 是反色） */
  0x2EU,              /* 关闭滚动 */
  0xAFU               /* 开显示 */
};

/* ============================== 模块内部状态 ============================== */
static I2C_HandleTypeDef *s_hi2c = NULL;   /* 用哪条 I2C（Init 时传入） */
static uint16_t s_addr7 = 0U;              /* 7 位地址：0x3C 或 0x3D */
static uint8_t  s_error = (uint8_t)SSD1306_ERROR_ABSENT;  /* 最后一次错误 */
static uint8_t  s_cursor_x = 0U;           /* 文字光标：列 0~127 */
static uint8_t  s_cursor_page = 0U;        /* 文字光标：页 0~7 */

/* 1KB 显存：128 列 x 8 页。这就是"屏幕的画面"在单片机里的样子。 */
static uint8_t  s_buffer[SSD1306_WIDTH * SSD1306_PAGE_COUNT];

/* ============================== 底层 I2C 发送 ============================= */
/* 发一串"命令"给屏幕。返回 0 成功，1 失败。
   为什么用 HAL_I2C_Mem_Write？因为它的"寄存器地址"位置正好就是 SSD1306 的
   控制字节：写 0x00 表示后面是命令，写 0x40 表示后面是显存数据。 */
static uint8_t SSD1306_WriteCommandBuf(const uint8_t *cmd, uint16_t len)
{
  /* 还没初始化、或者长度为 0，直接算失败，别去碰总线 */
  if ((s_hi2c == NULL) || (len == 0U))
  {
    return 1U;
  }

  if (HAL_I2C_Mem_Write(s_hi2c,
                        (uint16_t)(s_addr7 << 1),  /* 8 位地址 = 7 位左移 1 位 */
                        SSD1306_CTRL_COMMAND,      /* 控制字节 0x00：后面是命令 */
                        I2C_MEMADD_SIZE_8BIT,      /* 控制字节是 8 位 */
                        (uint8_t *)cmd,            /* 命令数组（要去掉 const） */
                        len,                       /* 一次发多少条 */
                        SSD1306_I2C_TIMEOUT_MS) != HAL_OK)
  {
    s_error = (uint8_t)SSD1306_ERROR_I2C;   /* 记下错误，上层会来查 */
    return 1U;
  }
  return 0U;
}

/* 发一串"像素数据"给屏幕（控制字节换成 0x40）。 */
static uint8_t SSD1306_WriteDataBuf(const uint8_t *data, uint16_t len)
{
  if ((s_hi2c == NULL) || (len == 0U))
  {
    return 1U;
  }

  if (HAL_I2C_Mem_Write(s_hi2c,
                        (uint16_t)(s_addr7 << 1),
                        SSD1306_CTRL_DATA,              /* 控制字节 0x40：后面是像素 */
                        I2C_MEMADD_SIZE_8BIT,
                        (uint8_t *)data,
                        len,
                        SSD1306_I2C_PAGE_TIMEOUT_MS) != HAL_OK)
  {
    s_error = (uint8_t)SSD1306_ERROR_I2C;
    return 1U;
  }
  return 0U;
}

/* ============================== 对外函数 ================================== */

/**
  * @brief  初始化屏幕：敲门 → 发初始化命令 → 清屏
  * @param  hi2c  已初始化的 I2C 句柄
  * @param  addr7 7 位地址（0x3C 最常见，0x3D 次之）
  */
SSD1306_Status SSD1306_Init(I2C_HandleTypeDef *hi2c, uint16_t addr7)
{
  /* 防御：空指针直接返回"不存在" */
  if (hi2c == NULL)
  {
    return SSD1306_ERROR_ABSENT;
  }

  s_hi2c = hi2c;     /* 记住用哪条 I2C */
  s_addr7 = addr7;   /* 记住地址 */
  s_cursor_x = 0U;   /* 光标回到左上角 */
  s_cursor_page = 0U;

  /* 屏幕刚上电需要一点时间才能收命令，等 50ms */
  HAL_Delay(50U);

  /* 敲门：这个地址有人应答吗？（试 3 次，每次最多 50ms） */
  if (HAL_I2C_IsDeviceReady(hi2c, (uint16_t)(addr7 << 1), 3U, 50U) != HAL_OK)
  {
    s_error = (uint8_t)SSD1306_ERROR_ABSENT;   /* 记下"没找到屏幕" */
    return SSD1306_ERROR_ABSENT;
  }

  s_error = (uint8_t)SSD1306_OK;   /* 先当成功，后面出错会改写它 */

  /* 把整张初始化命令表一次性发给屏幕 */
  if (SSD1306_WriteCommandBuf(SSD1306_InitSeq, (uint16_t)sizeof(SSD1306_InitSeq)) != 0U)
  {
    return SSD1306_ERROR_I2C;
  }

  /* 清空显存并刷一次全黑，确保屏幕上没有上电残留 */
  SSD1306_Fill(0U);
  SSD1306_UpdateScreen();

  /* 如果刷屏过程中出过错，这里返回失败 */
  if (s_error != (uint8_t)SSD1306_OK)
  {
    return SSD1306_ERROR_I2C;
  }

  return SSD1306_OK;
}

/* 返回当前用的 7 位地址（调试用） */
uint16_t SSD1306_GetAddress(void)
{
  return s_addr7;
}

/* 返回最后一次错误（main.c 用它判断屏幕是否还在线） */
uint8_t SSD1306_GetLastError(void)
{
  return s_error;
}

/* 把整块显存填成同一种颜色：color=0 全黑，color!=0 全白 */
void SSD1306_Fill(uint8_t color)
{
  /* 1 个字节管 8 个像素，所以全白就是每个字节都写 0xFF */
  uint8_t pattern = (color != 0U) ? 0xFFU : 0x00U;

  for (uint16_t i = 0U; i < (uint16_t)sizeof(s_buffer); i++)
  {
    s_buffer[i] = pattern;   /* 1024 个字节全部填同一个值 */
  }
}

/* 清屏 = 全黑 */
void SSD1306_Clear(void)
{
  SSD1306_Fill(0U);
}

/**
  * @brief  把 1KB 显存推给屏幕（一帧完整画面）
  * @note   按页发送：先告诉屏幕"我要写第 N 页、从第 0 列开始"，再发 128 字节
  */
void SSD1306_UpdateScreen(void)
{
  if (s_hi2c == NULL)   /* 没初始化过就不发 */
  {
    return;
  }

  for (uint8_t page = 0U; page < SSD1306_PAGE_COUNT; page++)   /* 8 页 */
  {
    /* 这三条命令是在"定位"：把写指针移到第 page 页的第 0 列 */
    uint8_t setup[3];
    setup[0] = (uint8_t)(0xB0U | page);   /* 0xB0~0xB7：选择第几页 */
    setup[1] = 0x00U;                     /* 列地址低 4 位 = 0 */
    setup[2] = 0x10U;                     /* 列地址高 4 位 = 0 */

    if (SSD1306_WriteCommandBuf(setup, 3U) != 0U)
    {
      return;                            /* 出错就退出，s_error 已被置位 */
    }

    /* 发这一页的 128 个字节（显存里连续的一段） */
    if (SSD1306_WriteDataBuf(&s_buffer[(uint16_t)page * SSD1306_WIDTH],
                             SSD1306_WIDTH) != 0U)
    {
      return;
    }
  }
}

/* 把文字光标移到 (x 列, page 页)。越界会被夹到边界，防止写坏显存。 */
void SSD1306_SetCursor(uint8_t x, uint8_t page)
{
  s_cursor_x = (x < SSD1306_WIDTH) ? x : (uint8_t)(SSD1306_WIDTH - 1U);
  s_cursor_page = (page < SSD1306_PAGE_COUNT) ? page : (uint8_t)(SSD1306_PAGE_COUNT - 1U);
}

/* 根据字符找到它在字模表里的位置。返回值指向该字符的 6 个字节。 */
static const uint8_t *SSD1306_GetGlyph(char ch)
{
  uint8_t c = (uint8_t)ch;

  /* 字模表里只存了大写，所以小写字母统一转成大写（'a'→'A' 相差 0x20） */
  if ((c >= (uint8_t)'a') && (c <= (uint8_t)'z'))
  {
    c = (uint8_t)(c - 0x20U);
  }

  /* 表里没有的字符（比如控制字符）统一画成 '?' */
  if ((c < SSD1306_FONT_FIRST_CHAR) || (c > SSD1306_FONT_LAST_CHAR))
  {
    c = (uint8_t)'?';
  }

  /* 表里每个字符占 SSD1306_FONT_WIDTH(6) 个字节，按序号偏移即可 */
  return &SSD1306_Font5x7[(uint16_t)(c - SSD1306_FONT_FIRST_CHAR) *
                          SSD1306_FONT_WIDTH];
}

/**
  * @brief  在当前光标处画一个字符，然后把光标右移 6 像素
  * @param  inverse 0 = 白字黑底；1 = 黑字白底（用于反白标题栏）
  */
static void SSD1306_PutGlyph(char ch, uint8_t inverse)
{
  const uint8_t *glyph = SSD1306_GetGlyph(ch);          /* 找到字模 */
  uint16_t base = (uint16_t)s_cursor_page * SSD1306_WIDTH;  /* 这一页的起始下标 */

  /* 一个字模 6 个字节 = 6 列，逐列搬到显存 */
  for (uint8_t i = 0U; i < SSD1306_FONT_WIDTH; i++)
  {
    uint16_t x = (uint16_t)s_cursor_x + i;

    if (x >= SSD1306_WIDTH)   /* 超出屏幕右边界就不画了（裁剪，不换行） */
    {
      break;
    }

    /* 反白只是"按位取反"：原来的白点变黑点，黑底变白底 */
    s_buffer[base + x] = (inverse != 0U) ? (uint8_t)(~glyph[i]) : glyph[i];
  }

  /* 光标右移一个字符宽（6 像素）；已经到边界就把光标停在边界外 */
  if (((uint16_t)s_cursor_x + SSD1306_FONT_WIDTH) < SSD1306_WIDTH)
  {
    s_cursor_x = (uint8_t)(s_cursor_x + SSD1306_FONT_WIDTH);
  }
  else
  {
    s_cursor_x = (uint8_t)SSD1306_WIDTH;
  }
}

/* 画一个普通字符（白字） */
void SSD1306_DrawChar(char ch)
{
  SSD1306_PutGlyph(ch, 0U);
}

/* 画一个反白字符（黑字白底） */
void SSD1306_DrawCharInverse(char ch)
{
  SSD1306_PutGlyph(ch, 1U);
}

/* 从光标处开始画一串普通文字 */
void SSD1306_WriteString(const char *str)
{
  if (str == NULL)
  {
    return;
  }
  while (*str != '\0')   /* 一直画到字符串结尾 */
  {
    SSD1306_PutGlyph(*str, 0U);
    str++;               /* 下一个字符 */
  }
}

/* 从光标处开始画一串反白文字 */
void SSD1306_WriteStringInverse(const char *str)
{
  if (str == NULL)
  {
    return;
  }
  while (*str != '\0')
  {
    SSD1306_PutGlyph(*str, 1U);
    str++;
  }
}

/* 一步到位：先定位再画普通文字（最常用） */
void SSD1306_WriteStringAt(uint8_t x, uint8_t page, const char *str)
{
  SSD1306_SetCursor(x, page);
  SSD1306_WriteString(str);
}

/* 一步到位：先定位再画反白文字 */
void SSD1306_WriteStringAtInverse(uint8_t x, uint8_t page, const char *str)
{
  SSD1306_SetCursor(x, page);
  SSD1306_WriteStringInverse(str);
}

/* ======================= 画点 / 画圆 / 局部刷屏 ========================== */

/* 点亮（color != 0）或熄灭一个像素。
   一个字节管 8 个竖像素，所以先算出"在第几页的第几列"，再用位掩码改其中一位。 */
void SSD1306_DrawPixel(uint8_t x, uint8_t y, uint8_t color)
{
  uint16_t index;
  uint8_t mask;

  if ((x >= SSD1306_WIDTH) || (y >= SSD1306_HEIGHT))
  {
    return;                             /* 越界直接忽略，省得写坏显存 */
  }

  index = (uint16_t)((y >> 3) * SSD1306_WIDTH) + x;   /* y/8 得到页号 */
  mask = (uint8_t)(1U << (y & 7U));                   /* 页内第几位 */

  if (color != 0U)
  {
    s_buffer[index] |= mask;            /* 置 1：点亮 */
  }
  else
  {
    s_buffer[index] &= (uint8_t)(~mask);/* 清 0：熄灭 */
  }
}

/* 把一块矩形区域清成黑色（只在显存里操作） */
void SSD1306_ClearArea(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
  uint8_t x;
  uint8_t y;

  if (x1 >= SSD1306_WIDTH)
  {
    x1 = (uint8_t)(SSD1306_WIDTH - 1U);
  }
  if (y1 >= SSD1306_HEIGHT)
  {
    y1 = (uint8_t)(SSD1306_HEIGHT - 1U);
  }
  if ((x0 > x1) || (y0 > y1))
  {
    return;
  }

  for (y = y0; y <= y1; y++)
  {
    for (x = x0; x <= x1; x++)
    {
      SSD1306_DrawPixel(x, y, 0U);
    }
  }
}

/* 画空心矩形边框（1 像素宽）：四条边分别画一遍即可（四个角重复画一次无妨） */
void SSD1306_DrawRect(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t color)
{
  uint8_t x;
  uint8_t y;

  if (x1 >= SSD1306_WIDTH)
  {
    x1 = (uint8_t)(SSD1306_WIDTH - 1U);
  }
  if (y1 >= SSD1306_HEIGHT)
  {
    y1 = (uint8_t)(SSD1306_HEIGHT - 1U);
  }
  if ((x0 > x1) || (y0 > y1))
  {
    return;
  }

  for (x = x0; x <= x1; x++)
  {
    SSD1306_DrawPixel(x, y0, color);   /* 上边 */
    SSD1306_DrawPixel(x, y1, color);   /* 下边 */
  }

  for (y = y0; y <= y1; y++)
  {
    SSD1306_DrawPixel(x0, y, color);   /* 左边 */
    SSD1306_DrawPixel(x1, y, color);   /* 右边 */
  }
}

/* 画实心圆。
   思路：逐行（dy）算出这一行的半宽 dx，然后把 [cx-dx, cx+dx] 这一整行刷白。
   半宽用"整数试出来"：找到最大的 dx 使 dx²+dy² ≤ r²，不需要浮点运算。 */
void SSD1306_DrawCircleFilled(int16_t cx, int16_t cy, int16_t radius)
{
  int16_t dy;
  int16_t dx;
  int16_t x;
  int32_t rr;

  if (radius <= 0)
  {
    /* 半径为 0 就退化成画一个点 */
    if ((cx >= 0) && (cy >= 0) &&
        (cx < (int16_t)SSD1306_WIDTH) && (cy < (int16_t)SSD1306_HEIGHT))
    {
      SSD1306_DrawPixel((uint8_t)cx, (uint8_t)cy, 1U);
    }
    return;
  }

  rr = (int32_t)radius * (int32_t)radius;

  for (dy = -radius; dy <= radius; dy++)
  {
    dx = 0;
    /* 试探：dx 从 0 开始加，直到再加 1 就超出圆外 */
    while (((int32_t)(dx + 1) * (int32_t)(dx + 1)) + ((int32_t)dy * (int32_t)dy) <= rr)
    {
      dx++;
    }

    for (x = -dx; x <= dx; x++)
    {
      int16_t px = (int16_t)(cx + x);
      int16_t py = (int16_t)(cy + dy);

      /* 逐点做越界检查，所以圆被屏幕边缘切掉时也不会写坏显存 */
      if ((px >= 0) && (py >= 0) &&
          (px < (int16_t)SSD1306_WIDTH) && (py < (int16_t)SSD1306_HEIGHT))
      {
        SSD1306_DrawPixel((uint8_t)px, (uint8_t)py, 1U);
      }
    }
  }
}

/**
  * @brief  局部刷新：只把一块矩形区域推给屏幕
  * @note   显存的排布是"按页"的，所以先把 y 换成页号，
  *         再对每一页设置起始列，然后只发这一段字节
  */
void SSD1306_UpdateArea(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
  uint8_t page;
  uint8_t page_first;
  uint8_t page_last;
  uint16_t len;

  if (s_hi2c == NULL)
  {
    return;
  }
  if (x1 >= SSD1306_WIDTH)
  {
    x1 = (uint8_t)(SSD1306_WIDTH - 1U);
  }
  if (y1 >= SSD1306_HEIGHT)
  {
    y1 = (uint8_t)(SSD1306_HEIGHT - 1U);
  }
  if ((x0 > x1) || (y0 > y1))
  {
    return;
  }

  page_first = (uint8_t)(y0 >> 3);      /* 起始页 = 起始行 / 8 */
  page_last = (uint8_t)(y1 >> 3);       /* 结束页 */
  len = (uint16_t)(x1 - x0 + 1U);       /* 每页要发多少个字节 */

  for (page = page_first; page <= page_last; page++)
  {
    uint8_t setup[3];
    setup[0] = (uint8_t)(0xB0U | page);              /* 选第几页 */
    setup[1] = (uint8_t)(0x00U | (x0 & 0x0FU));      /* 起始列低 4 位 */
    setup[2] = (uint8_t)(0x10U | ((x0 >> 4) & 0x0FU));/* 起始列高 4 位 */

    if (SSD1306_WriteCommandBuf(setup, 3U) != 0U)
    {
      return;
    }

    if (SSD1306_WriteDataBuf(&s_buffer[((uint16_t)page * SSD1306_WIDTH) + x0],
                             len) != 0U)
    {
      return;
    }
  }
}
