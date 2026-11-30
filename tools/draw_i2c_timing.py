#!/usr/bin/env python3
"""Draw an accurate I2C frame timing diagram (write transaction).

Used to explain the two timing rules:
  1. SDA may only change while SCL is LOW; it is sampled while SCL is HIGH.
  2. START/STOP are the only SDA transitions that happen while SCL is HIGH.

Output: doc/i2c_timing.png
Run:    python tools/draw_i2c_timing.py
"""

import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle

plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei", "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False

ADDR = 0xD0          # 地址 + 写
ADDR_BITS = [(ADDR >> (7 - i)) & 1 for i in range(8)]
DATA = 0x3C          # 数据字节
DATA_BITS = [(DATA >> (7 - i)) & 1 for i in range(8)]

# ---- 时间轴（单位：1 = 半个时钟周期） --------------------------------------
T_START = 2.0        # SDA 在 SCL 高电平期间下降
T_CLOCK0 = 3.0       # 第一个时钟开始（先低电平）
BIT = 2.0            # 一个时钟周期
N_BITS = 18          # 8 地址 + 1 ACK + 8 数据 + 1 ACK
T_CLOCK_END = T_CLOCK0 + N_BITS * BIT          # 39
T_STOP = T_CLOCK_END + 2.5                     # 41.5：SDA 在 SCL 高电平期间上升
T_END = T_STOP + 3.0


def scl_value(t):
    if t < T_CLOCK0 or t >= T_CLOCK_END:
        return 1
    phase = (t - T_CLOCK0) % BIT
    return 0 if phase < BIT / 2 else 1


def sda_value(t):
    if t < T_START:
        return 1
    if t < T_CLOCK0:
        return 0                                   # START 之后拉低
    if t < T_CLOCK_END:
        k = int((t - T_CLOCK0) // BIT)
        if k < 8:
            return ADDR_BITS[k]
        if k == 8:
            return 0                               # 从机 ACK
        if k < 17:
            return DATA_BITS[k - 9]
        return 0                                   # 从机 ACK
    if t < T_STOP:
        return 0                                   # 主机为 STOP 做准备，保持低
    return 1                                       # STOP：SCL 高电平期间上升


def sample(fn, t0, t1, dt=0.002):
    ts, vs = [], []
    t = t0
    while t <= t1:
        ts.append(t)
        vs.append(fn(t))
        t += dt
    return ts, vs


fig, ax = plt.subplots(figsize=(16, 6.2), dpi=110)
Y_SCL, Y_SDA, AMP = 3.0, 1.2, 0.9

# ---- 波形 ------------------------------------------------------------------
for name, fn, y, color in (("SCL", scl_value, Y_SCL, "#1f77b4"),
                           ("SDA", sda_value, Y_SDA, "#d62728")):
    ts, vs = sample(fn, -0.3, T_END)
    ax.plot(ts, [y + v * AMP for v in vs], color=color, lw=2.6, solid_joinstyle="miter")
    ax.text(-0.55, y + AMP / 2, name, fontsize=15, fontweight="bold",
            ha="right", va="center", color=color)

# ---- 采样点：每个 SCL 上升沿（高电平中点） ---------------------------------
for k in range(N_BITS):
    t = T_CLOCK0 + k * BIT + BIT * 0.75
    ax.plot([t, t], [Y_SCL + AMP + 0.05, Y_SDA + AMP + 0.55], color="0.65",
            ls=":", lw=1.1, zorder=1)
    ax.plot(t, Y_SDA + AMP + 0.6, marker="v", color="0.45", markersize=6)

# ---- 高电平区间淡色底纹（可变化 / 不可变化的分界） -------------------------
t = T_CLOCK0
while t < T_CLOCK_END:
    ax.axvspan(t + BIT / 2, t + BIT, color="#1f77b4", alpha=0.07, lw=0)
    t += BIT

# ---- 关键标注 --------------------------------------------------------------
ax.annotate("START\nSCL 保持高，SDA 由高变低",
            xy=(T_START, Y_SDA + AMP), xytext=(T_START - 1.2, Y_SDA - 1.05),
            fontsize=11, ha="center", va="top", color="#8b0000",
            arrowprops=dict(arrowstyle="->", color="#8b0000", lw=1.6))
ax.annotate("STOP\nSCL 保持高，SDA 由低变高",
            xy=(T_STOP, Y_SDA + AMP), xytext=(T_STOP + 0.4, Y_SDA - 0.15),
            fontsize=11, ha="center", va="top", color="#8b0000",
            arrowprops=dict(arrowstyle="->", color="#8b0000", lw=1.6))

# 地址 / ACK / 数据 / ACK 的分组括号
def bracket(t0, t1, text, y, color="0.25"):
    ax.annotate("", xy=(t0, y), xytext=(t1, y),
                arrowprops=dict(arrowstyle="<->", color=color, lw=1.2))
    ax.text((t0 + t1) / 2, y + 0.18, text, ha="center", va="bottom",
            fontsize=12, color=color)


bracket(T_CLOCK0, T_CLOCK0 + 8 * BIT, "地址 0xD0（写：7 位地址 + 0）", Y_SCL + AMP + 1.35)
bracket(T_CLOCK0 + 8 * BIT, T_CLOCK0 + 9 * BIT, "ACK", Y_SCL + AMP + 0.75, "#2ca02c")
bracket(T_CLOCK0 + 9 * BIT, T_CLOCK0 + 17 * BIT, "数据 0x3C（8 位）", Y_SCL + AMP + 1.35)
bracket(T_CLOCK0 + 17 * BIT, T_CLOCK0 + 18 * BIT, "ACK", Y_SCL + AMP + 0.75, "#2ca02c")

ax.text(0.6, Y_SCL + AMP + 0.45, "空闲\n两线都是高", fontsize=10, ha="center",
        va="bottom", color="0.4")

# ---- 两条规则的文字说明 ----------------------------------------------------
ax.text(T_END * 0.5, -0.55,
        "浅蓝色 = SCL 高电平期间：SDA 必须稳定（此刻被采样，SDA 的变化只允许出现在低电平）\n"
        "SCL 高电平期间如果 SDA 变了 → 一定是 START 或 STOP，绝不会被当成数据位\n▼ 标记 = 采样点（每个 SCL 高电平中点，此刻 SDA 必须稳定）",
        fontsize=12, ha="center", va="top", color="0.2")

ax.set_xlim(-1.4, T_END)
ax.set_ylim(-1.9, 6.6)
ax.axis("off")
ax.set_title("I2C 一帧写操作的真实时序：START → 地址 → ACK → 数据 → ACK → STOP",
             fontsize=15, pad=6)

out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   "doc", "i2c_timing.png")
os.makedirs(os.path.dirname(out), exist_ok=True)
fig.tight_layout()
fig.savefig(out, facecolor="white")
print("wrote", out)
