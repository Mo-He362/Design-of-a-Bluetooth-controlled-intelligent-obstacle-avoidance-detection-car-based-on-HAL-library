/**
  ******************************************************************************
  * @file    ssd1306_font.h
  * @brief   5x7 点阵 ASCII 字模（0x20~0x5F，共 64 个字符）
  *
  * 【字模是什么】
  *   把字符画在 5 列 x 7 行的方格纸上，黑点记 1、白点记 0，
  *   再把每一列竖着的 7 个点打包成一个字节，就是一个字符的点阵数据。
  *   本文件每个字符占 6 字节：前 5 字节是 5 列点阵，第 6 字节留空当字间距。
  *   每个字节的 bit0 = 最上面一行；第 8 行留空，让上下两行字之间有缝隙。
  *
  * 【怎么改字模】
  *   不要手改本文件！改 tools/gen_font.py 里的 ASCII 图形，
  *   然后运行 python tools/gen_font.py 重新生成。
  ******************************************************************************
  */

#ifndef SSD1306_FONT_H
#define SSD1306_FONT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define SSD1306_FONT_FIRST_CHAR  0x20U  /* ' ' */
#define SSD1306_FONT_LAST_CHAR   0x5FU  /* '_' */
#define SSD1306_FONT_WIDTH       6U      /* column advance include spacing */
#define SSD1306_FONT_HEIGHT      8U      /* 7 pixel glyph + 1 blank row   */

/* Glyph data: 64 glyphs x 6 bytes = 384 bytes. */
extern const uint8_t SSD1306_Font5x7[];

#ifdef __cplusplus
}
#endif

#endif /* SSD1306_FONT_H */
