#!/usr/bin/env python3
"""Render a 1:1 preview of the two-ball screen (tilt ball + joystick ball).

Faithful to the firmware:
  * left ball position: same formula as App_TiltPosition() in Src/main.c
  * right ball position: same formula as App_JoyPosition() in Src/main.c
  * circle rasterisation: same integer algorithm as SSD1306_DrawCircleFilled()
  * geometry constants are read back from Inc/main.h and cross-checked
  * joystick mapping (raw >> 4) - 127 is verified numerically

Output: doc/display_preview.png
Run:    python tools/preview_display.py
"""

import os
import re

from PIL import Image, ImageDraw, ImageFont

W, H = 128, 64
PAGES = H // 8

FONT_FIRST, FONT_LAST, FONT_W = 0x20, 0x5F, 6

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


# --------------------------------------------------------------------------- #
# 从 main.h 读回几何参数，保证预览和固件用的是同一套数
# --------------------------------------------------------------------------- #
def read_defines():
    with open(os.path.join(HERE, "Inc", "main.h"), encoding="utf-8") as f:
        text = f.read()
    values = {}
    for name in ("APP_BALL_CENTER", "APP_BALL_RADIUS", "APP_BALL_FULL_SCALE_DEG",
                 "APP_JOY_CENTER_X", "APP_JOY_CENTER_Y",
                 "APP_JOY_AREA_X0", "APP_JOY_AREA_X1", "APP_JOY_VALUE_MAX"):
        m = re.search(r"#define\s+%s\s+([0-9.]+)f?" % name, text)
        assert m, "main.h 里找不到 %s" % name
        values[name] = float(m.group(1))
    assert re.search(r"#define\s+APP_JOY_MAX_OFFSET\s+\(APP_BALL_MAX_OFFSET\)", text), \
        "右球的最大偏移必须和左球一致"
    return values, text


DEF, MAIN_H = read_defines()
BALL_CENTER = int(DEF["APP_BALL_CENTER"])
BALL_RADIUS = int(DEF["APP_BALL_RADIUS"])
BALL_FULL_SCALE = DEF["APP_BALL_FULL_SCALE_DEG"]
BALL_MAX_OFFSET = BALL_CENTER - BALL_RADIUS - 1

JOY_CX = int(DEF["APP_JOY_CENTER_X"])
JOY_CY = int(DEF["APP_JOY_CENTER_Y"])
JOY_X0 = int(DEF["APP_JOY_AREA_X0"])
JOY_X1 = int(DEF["APP_JOY_AREA_X1"])
JOY_VALUE_MAX = int(DEF["APP_JOY_VALUE_MAX"])
JOY_MAX_OFFSET = BALL_MAX_OFFSET

assert JOY_X0 == 64 and JOY_X1 == 127 and JOY_CX == 96 and JOY_CY == 32
assert JOY_VALUE_MAX == 128


# --------------------------------------------------------------------------- #
# joystick mapping / geometry
# --------------------------------------------------------------------------- #
def map_joy(raw):
    """与 joystick.c 的 joystick_map() 一致：12 位 → -127..128"""
    return (raw >> 4) - 127


def joy_position(jx, jy):
    """与 App_JoyPosition() 一致"""
    scale = JOY_MAX_OFFSET / JOY_VALUE_MAX
    dx = clamp(jx * scale, -JOY_MAX_OFFSET, JOY_MAX_OFFSET)
    dy = clamp(jy * scale, -JOY_MAX_OFFSET, JOY_MAX_OFFSET)
    return JOY_CX + round_half(dx), JOY_CY + round_half(dy)


def clamp(v, lo, hi):
    return lo if v < lo else (hi if v > hi else v)


def round_half(v):
    return int(v + 0.5) if v >= 0 else int(v - 0.5)


def tilt_position(roll_deg, pitch_deg):
    """与 App_TiltPosition() 一致"""
    scale = BALL_MAX_OFFSET / BALL_FULL_SCALE
    dx = clamp(pitch_deg * scale, -BALL_MAX_OFFSET, BALL_MAX_OFFSET)
    dy = clamp(-roll_deg * scale, -BALL_MAX_OFFSET, BALL_MAX_OFFSET)
    return BALL_CENTER + round_half(dx), BALL_CENTER + round_half(dy)


# --------------------------------------------------------------------------- #
# font table (fault page only)
# --------------------------------------------------------------------------- #
def load_font():
    path = os.path.join(HERE, "Src", "ssd1306_font.c")
    with open(path, "r", encoding="utf-8") as f:
        text = f.read()
    body = re.search(r"SSD1306_Font5x7\[\]\s*=\s*\{(.*?)\};", text, re.S).group(1)
    data = []
    for line in body.splitlines():
        line = line.strip()
        if line.startswith("0x"):
            data.extend(int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", line.split("/*")[0]))
    assert len(data) == (FONT_LAST - FONT_FIRST + 1) * FONT_W
    return data


FONT = load_font()


def glyph(ch):
    c = ord(ch)
    if ord("a") <= c <= ord("z"):
        c -= 0x20
    if c < FONT_FIRST or c > FONT_LAST:
        c = ord("?")
    base = (c - FONT_FIRST) * FONT_W
    return FONT[base:base + FONT_W]


# --------------------------------------------------------------------------- #
# frame buffer - mirrors ssd1306.c
# --------------------------------------------------------------------------- #
class Screen:
    def __init__(self):
        self.buf = bytearray(W * PAGES)

    def clear(self):
        self.buf = bytearray(W * PAGES)

    def pixel(self, x, y, color=1):
        if 0 <= x < W and 0 <= y < H:
            idx = (y >> 3) * W + x
            if color:
                self.buf[idx] |= 1 << (y & 7)
            else:
                self.buf[idx] &= ~(1 << (y & 7)) & 0xFF

    def circle_filled(self, cx, cy, radius):
        rr = radius * radius
        for dy in range(-radius, radius + 1):
            dx = 0
            while (dx + 1) * (dx + 1) + dy * dy <= rr:
                dx += 1
            for x in range(-dx, dx + 1):
                self.pixel(cx + x, cy + dy, 1)

    def text_at(self, x, page, s, inverse=False):
        for ch in s:
            g = glyph(ch)
            base = page * W
            for i in range(FONT_W):
                px = x + i
                if px >= W:
                    break
                self.buf[base + px] = (~g[i]) & 0xFF if inverse else g[i]
            x += FONT_W

    def clear_area(self, x0, y0, x1, y1):
        for y in range(max(0, y0), min(H - 1, y1) + 1):
            for x in range(max(0, x0), min(W - 1, x1) + 1):
                self.pixel(x, y, 0)

    def draw_rect(self, x0, y0, x1, y1, color=1):
        for x in range(x0, x1 + 1):
            self.pixel(x, y0, color)
            self.pixel(x, y1, color)
        for y in range(y0, y1 + 1):
            self.pixel(x0, y, color)
            self.pixel(x1, y, color)

    def text_centered(self, page, s):
        x = (W - len(s) * FONT_W) // 2
        self.text_at(x, page, s)


def scene(roll, pitch, jx, jy):
    scr = Screen()
    scr.clear()
    tb = tilt_position(roll, pitch)
    jb = joy_position(jx, jy)
    scr.circle_filled(tb[0], tb[1], BALL_RADIUS)
    scr.circle_filled(jb[0], jb[1], BALL_RADIUS)
    return scr, tb, jb


# 与 Src/toast.c 一致：边框范围、两行文字的页号
TOAST_X0, TOAST_X1, TOAST_Y0, TOAST_Y1 = 8, 119, 12, 47
TOAST_TITLE_PAGE, TOAST_VALUE_PAGE = 2, 4


def toast_over(scr, title, value):
    """在已有画面上叠加中央悬浮窗（等价于 Toast_Show）"""
    scr.clear_area(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1)
    scr.draw_rect(TOAST_X0, TOAST_Y0, TOAST_X1, TOAST_Y1, 1)
    scr.text_centered(TOAST_TITLE_PAGE, title)
    scr.text_centered(TOAST_VALUE_PAGE, value)
    return scr


def fault_screen(scan=(0x3C,)):
    scr = Screen()
    scr.clear()
    rows = ["  MPU6050 NOT FOUND   ",
            "WHY: NO ACK 0X68/0X69",
            "I2C1 PB6=SCL PB7=SDA",
            "SCAN:" + "".join(" %02X" % a for a in scan),
            "CHECK AD0 -> GND",
            "CHECK SDA/SCL/VCC",
            "GND MUST BE COMMON",
            "RETRY EVERY 1S"]
    scr.text_at(0, 0, rows[0], inverse=True)
    for i in range(1, PAGES):
        scr.text_at(0, i, rows[i])
    return scr


# --------------------------------------------------------------------------- #
# rendering
# --------------------------------------------------------------------------- #
def to_image(scr, scale=4):
    img = Image.new("RGB", (W, H), (0, 0, 0))
    px = img.load()
    for page in range(PAGES):
        for x in range(W):
            byte = scr.buf[page * W + x]
            for bit in range(8):
                if byte & (1 << bit):
                    px[x, page * 8 + bit] = (0, 210, 255)
    return img.resize((W * scale, H * scale), Image.NEAREST)


def cjk_font(size=15):
    for name in ("msyh.ttc", "msyhbd.ttc", "simhei.ttf", "simsun.ttc"):
        try:
            return ImageFont.truetype(os.path.join("C:\\Windows\\Fonts", name), size)
        except OSError:
            continue
    return ImageFont.load_default()


def main():
    with open(os.path.join(HERE, "Src", "main.c"), encoding="utf-8") as f:
        firmware = f.read()
    with open(os.path.join(HERE, "Src", "joystick.c"), encoding="utf-8") as f:
        joy_src = f.read()

    for literal in ("  MPU6050 NOT FOUND   ", "WHY: NO ACK 0X68/0X69",
                    "CHECK AD0 -> GND", "CHECK SDA/SCL/VCC",
                    "GND MUST BE COMMON", "RETRY EVERY 1S"):
        assert literal in firmware, "main.c 缺少 %r" % literal
    assert "raw >> 4" in joy_src and "- 127" in joy_src, "joystick.c 的映射公式变了"

    # 映射范围检查：0..4095 -> -127..128
    assert map_joy(0) == -127 and map_joy(4095) == 128, "映射范围不对"
    assert map_joy(2047) == 0 and map_joy(2048) == 1, "中心附近应为 0/1"

    panels = [
        ("都居中", 0.0, 0.0, 0, 0),
        ("右倾30° / 摇杆右推", 0.0, 30.0, 96, 0),
        ("前抬30° / 摇杆上推", 30.0, 0.0, 0, -96),
        ("左倾30° / 摇杆左下", -30.0, -30.0, -96, 96),
        ("摇杆右下极限", 0.0, 0.0, 128, 128),
        ("摇杆左上极限", 0.0, 0.0, -127, -127),
        ("姿态右下45° / 摇杆居中", +45.0, +45.0, 0, 0),
    ]

    frames = []
    for label, roll, pitch, jx, jy in panels:
        scr, tb, jb = scene(roll, pitch, jx, jy)
        # 左球必须完整落在 0..63，右球必须完整落在 64..127
        assert tb[0] - BALL_RADIUS >= 0 and tb[0] + BALL_RADIUS <= 63, (label, tb)
        assert jb[0] - BALL_RADIUS >= JOY_X0 and jb[0] + BALL_RADIUS <= JOY_X1, (label, jb)
        assert 0 <= tb[1] - BALL_RADIUS and tb[1] + BALL_RADIUS <= 63, (label, tb)
        assert 0 <= jb[1] - BALL_RADIUS and jb[1] + BALL_RADIUS <= 63, (label, jb)
        frames.append((label, scr, tb, jb))
        print("%-14s 左球(%2d,%2d)  右球(%2d,%2d)" % (label, tb[0], tb[1], jb[0], jb[1]))

    # 三个状态变化时的居中悬浮窗（叠加在双球画面之上）
    for title, value in (("POWER", "ON"), ("MODE", "AUTO"), ("SOURCE", "GYRO")):
        scr, _, _ = scene(0.0, 0.0, 0, 0)
        toast_over(scr, title, value)
        frames.append(("%s %s" % (title, value), scr, None, None))

    frames.append(("传感器掉线", fault_screen(), None, None))

    scale = 4
    pad = 14
    label_h = 26
    cols = 4
    rows = (len(frames) + cols - 1) // cols
    cell_w = W * scale
    cell_h = H * scale

    canvas = Image.new("RGB",
                       (cell_w * cols + pad * (cols + 1),
                        (cell_h + label_h) * rows + pad * (rows + 1)),
                       (24, 24, 28))
    draw = ImageDraw.Draw(canvas)
    font = cjk_font(15)

    for i, (label, scr, tb, jb) in enumerate(frames):
        cx = pad + (i % cols) * (cell_w + pad)
        cy = pad + (i // cols) * (cell_h + label_h + pad) + label_h
        canvas.paste(to_image(scr, scale), (cx, cy))

        # 预览里用灰色虚线标出左右两块 64x64 的分界（真机上没有这条线）
        if tb is not None:
            x64 = cx + 64 * scale
            for y in range(cy, cy + cell_h, 8):
                draw.line([(x64, y), (x64, min(y + 4, cy + cell_h))], fill=(90, 90, 96))

        text = label if tb is None else "%s  左(%d,%d) 右(%d,%d)" % (
            label, tb[0], tb[1], jb[0], jb[1])
        draw.text((cx, cy - label_h + 4), text, fill=(225, 225, 225), font=font)

    out_dir = os.path.join(HERE, "doc")
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, "display_preview.png")
    canvas.save(out)
    print("wrote", out, canvas.size)
    print("提示：灰色竖虚线只是预览里标出左右分界，真机屏幕上只有两个球。")


if __name__ == "__main__":
    main()
