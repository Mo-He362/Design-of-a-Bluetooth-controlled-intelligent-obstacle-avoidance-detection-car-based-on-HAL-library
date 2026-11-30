#!/usr/bin/env python3
"""Generate the 5x7 ASCII font table used by the SSD1306 driver.

The font is hand drawn as ASCII art (7 rows x 5 columns per glyph) and packed
into 6 bytes per glyph (5 glyph columns + 1 blank spacing column, 8 rows per
byte, bit 0 = top row).

Output:
    Inc/ssd1306_font.h   - declarations / metrics
    Src/ssd1306_font.c   - the packed table for 0x20..0x5F

Run:  python tools/gen_font.py
"""

import os

# --- glyphs -----------------------------------------------------------------
# Every glyph is 7 rows of 5 characters, '#' = pixel on.
GLYPHS = {
    " ": ("     ", "     ", "     ", "     ", "     ", "     ", "     "),
    "!": ("  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "),
    '"': (" # # ", " # # ", "     ", "     ", "     ", "     ", "     "),
    "#": (" # # ", " # # ", "#####", " # # ", "#####", " # # ", " # # "),
    "$": ("  #  ", " ####", "# #  ", " ### ", "  # #", "#### ", "  #  "),
    "%": ("##  #", "## # ", "   # ", "  #  ", " #   ", " # ##", "#  ##"),
    "&": (" ##  ", "#  # ", "# #  ", " #   ", "# # #", "#  # ", " ## #"),
    "'": ("  #  ", "  #  ", "     ", "     ", "     ", "     ", "     "),
    "(": ("   # ", "  #  ", " #   ", " #   ", " #   ", "  #  ", "   # "),
    ")": (" #   ", "  #  ", "   # ", "   # ", "   # ", "  #  ", " #   "),
    "*": ("     ", "  #  ", "# # #", " ### ", "# # #", "  #  ", "     "),
    "+": ("     ", "  #  ", "  #  ", "#####", "  #  ", "  #  ", "     "),
    ",": ("     ", "     ", "     ", "     ", "  ## ", "  #  ", " #   "),
    "-": ("     ", "     ", "     ", "#####", "     ", "     ", "     "),
    ".": ("     ", "     ", "     ", "     ", "     ", " ##  ", " ##  "),
    "/": ("     #", "    #", "   # ", "  #  ", " #   ", "#    ", "#    "),
    "0": (" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "),
    "1": ("  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "),
    "2": (" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"),
    "3": ("#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "),
    "4": ("   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "),
    "5": ("#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "),
    "6": ("  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "),
    "7": ("#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "),
    "8": (" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "),
    "9": (" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "),
    ":": ("     ", " ##  ", " ##  ", "     ", " ##  ", " ##  ", "     "),
    ";": ("     ", "  ## ", "  ## ", "     ", "  ## ", "  #  ", " #   "),
    "<": ("   # ", "  #  ", " #   ", "#    ", " #   ", "  #  ", "   # "),
    "=": ("     ", "     ", "#####", "     ", "#####", "     ", "     "),
    ">": ("#    ", " #   ", "  #  ", "   # ", "  #  ", " #   ", "#    "),
    "?": (" ### ", "#   #", "    #", "   # ", "  #  ", "     ", "  #  "),
    "@": (" ### ", "#   #", "# ###", "# # #", "# ###", "#    ", " ### "),
    "A": (" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"),
    "B": ("#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "),
    "C": (" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "),
    "D": ("#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "),
    "E": ("#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"),
    "F": ("#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "),
    "G": (" ### ", "#   #", "#    ", "#  ##", "#   #", "#   #", " ### "),
    "H": ("#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"),
    "I": (" ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "),
    "J": ("    #", "    #", "    #", "    #", "#   #", "#   #", " ### "),
    "K": ("#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"),
    "L": ("#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"),
    "M": ("#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"),
    "N": ("#   #", "##  #", "# # #", "#  ##", "#   #", "#   #", "#   #"),
    "O": (" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "),
    "P": ("#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "),
    "Q": (" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"),
    "R": ("#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"),
    "S": (" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "),
    "T": ("#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "),
    "U": ("#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "),
    "V": ("#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "),
    "W": ("#   #", "#   #", "#   #", "# # #", "# # #", "## ##", "#   #"),
    "X": ("#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"),
    "Y": ("#   #", "#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  "),
    "Z": ("#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"),
    "[": (" ### ", " #   ", " #   ", " #   ", " #   ", " #   ", " ### "),
    "\\": ("#    ", "#    ", " #   ", "  #  ", "   # ", "    #", "     #"),
    "]": (" ### ", "   # ", "   # ", "   # ", "   # ", "   # ", " ### "),
    "^": ("  #  ", " # # ", "#   #", "     ", "     ", "     ", "     "),
    "_": ("     ", "     ", "     ", "     ", "     ", "     ", "#####"),
}

FIRST = 0x20
LAST = 0x5F
CELL_W = 6      # glyph columns + 1 blank spacing column
CELL_H = 8      # 7 glyph rows + 1 blank row


def glyph_bytes(rows):
    """Pack one ASCII-art glyph into CELL_W bytes (column major, LSB = top)."""
    cols = []
    for c in range(CELL_W):
        value = 0
        for r in range(CELL_H):
            if c < 5 and r < 7 and rows[r][c] == "#":
                value |= 1 << r
        cols.append(value)
    return cols


def main():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    chars = [chr(i) for i in range(FIRST, LAST + 1)]
    missing = [c for c in chars if c not in GLYPHS]
    if missing:
        raise SystemExit("missing glyphs: %r" % missing)

    # --- header ------------------------------------------------------------
    h = []
    h.append("/**")
    h.append("  ******************************************************************************")
    h.append("  * @file    ssd1306_font.h")
    h.append("  * @brief   5x7 点阵 ASCII 字模（0x20~0x5F，共 64 个字符）")
    h.append("  *")
    h.append("  * 【字模是什么】")
    h.append("  *   把字符画在 5 列 x 7 行的方格纸上，黑点记 1、白点记 0，")
    h.append("  *   再把每一列竖着的 7 个点打包成一个字节，就是一个字符的点阵数据。")
    h.append("  *   本文件每个字符占 %d 字节：前 5 字节是 5 列点阵，第 6 字节留空当字间距。" % CELL_W)
    h.append("  *   每个字节的 bit0 = 最上面一行；第 8 行留空，让上下两行字之间有缝隙。")
    h.append("  *")
    h.append("  * 【怎么改字模】")
    h.append("  *   不要手改本文件！改 tools/gen_font.py 里的 ASCII 图形，")
    h.append("  *   然后运行 python tools/gen_font.py 重新生成。")
    h.append("  ******************************************************************************")
    h.append("  */")
    h.append("")
    h.append("#ifndef SSD1306_FONT_H")
    h.append("#define SSD1306_FONT_H")
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append('extern "C" {')
    h.append("#endif")
    h.append("")
    h.append("#include <stdint.h>")
    h.append("")
    h.append("#define SSD1306_FONT_FIRST_CHAR  0x%02XU  /* ' ' */" % FIRST)
    h.append("#define SSD1306_FONT_LAST_CHAR   0x%02XU  /* '_' */" % LAST)
    h.append("#define SSD1306_FONT_WIDTH       %dU      /* column advance include spacing */" % CELL_W)
    h.append("#define SSD1306_FONT_HEIGHT      %dU      /* 7 pixel glyph + 1 blank row   */" % CELL_H)
    h.append("")
    h.append("/* Glyph data: %d glyphs x %d bytes = %d bytes. */" % (len(chars), CELL_W, len(chars) * CELL_W))
    h.append("extern const uint8_t SSD1306_Font5x7[];")
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append("}")
    h.append("#endif")
    h.append("")
    h.append("#endif /* SSD1306_FONT_H */")
    h.append("")
    with open(os.path.join(here, "Inc", "ssd1306_font.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(h))

    # --- table -------------------------------------------------------------
    c = []
    c.append("/**")
    c.append("  ******************************************************************************")
    c.append("  * @file    ssd1306_font.c")
    c.append("  * @brief   5x7 点阵字模数据表（0x20~0x5F）")
    c.append("  *          每个字符 6 个字节，按列存放，bit0 是最上面一行。")
    c.append("  *          由 tools/gen_font.py 自动生成，请不要手改。")
    c.append("  ******************************************************************************")
    c.append("  */")
    c.append("")
    c.append('#include "ssd1306_font.h"')
    c.append("")
    c.append("const uint8_t SSD1306_Font5x7[] = {")
    for ch in chars:
        cols = glyph_bytes(GLYPHS[ch])
        body = ", ".join("0x%02X" % v for v in cols)
        c.append("    %s,  /* 0x%02X '%s' */" % (body, ord(ch), ch if ch != "\\" else "\\\\"))
    c.append("};")
    c.append("")
    with open(os.path.join(here, "Src", "ssd1306_font.c"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(c))

    print("font: %d glyphs, %d bytes" % (len(chars), len(chars) * CELL_W))


if __name__ == "__main__":
    main()
