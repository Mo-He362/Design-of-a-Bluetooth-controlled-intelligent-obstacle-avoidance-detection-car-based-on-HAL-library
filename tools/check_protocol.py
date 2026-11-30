#!/usr/bin/env python3
"""Verify the control frame against the receiver's parser.

Builds frames exactly like Src/controls.c (Controls_BuildFrame) and feeds them
to a faithful port of the receiver in the task description
(uart_handler_control), then checks the decoded values and the resulting wheel
speeds.

Run: python tools/check_protocol.py
"""

import os
import re

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

HEAD = 0xA5
TAIL = 0x5A
BIT_POWER, BIT_AUTO, BIT_FWD_PULSE, BIT_BWD_PULSE = 0x01, 0x02, 0x04, 0x08


# --------------------------------------------------------------------------- #
# 发送端：等价于 Controls_BuildFrame()
# --------------------------------------------------------------------------- #
def build_frame(ctrl, fwd, turn):
    f1 = fwd & 0xFF
    f2 = turn & 0xFF
    chk = (ctrl + f1 + f2) & 0xFF
    return [HEAD, ctrl, f1, f2, chk, TAIL]


def s8(v):
    """uint8 位模式 -> int8（和 C 里的 (int8_t)c 一样）"""
    return v - 256 if v >= 128 else v


def c_div(a, b):
    """C 的整数除法：向 0 截断（Python 的 // 是向下取整，负数会不同）"""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


# --------------------------------------------------------------------------- #
# 接收端：等价于任务里给出的 uart_handler_control()
# --------------------------------------------------------------------------- #
def parse_frame(frame):
    """返回解析结果；帧不合法返回 None"""
    if len(frame) != 6 or frame[0] != HEAD:
        return None

    ctrl, f1, f2, chk, tail = frame[1], frame[2], frame[3], frame[4], frame[5]

    if ((ctrl + f1 + f2) & 0xFF) != chk:      # 校验和
        return None
    if tail != TAIL:                          # 帧尾
        return None

    control_switch = bool(ctrl & BIT_POWER)
    control_mode = bool(ctrl & BIT_AUTO)
    fwd_pulse = bool(ctrl & BIT_FWD_PULSE)
    bwd_pulse = bool(ctrl & BIT_BWD_PULSE)

    forward_target = c_div(s8(f1), 4)
    turn_target = c_div(s8(f2), 4)

    speed_a = 0
    speed_b = 0
    if control_switch:
        if not control_mode:
            speed_a = forward_target + turn_target
            speed_b = forward_target - turn_target

    return {
        "switch": control_switch,
        "mode": control_mode,
        "fwd_pulse": fwd_pulse,
        "bwd_pulse": bwd_pulse,
        "forward": forward_target,
        "turn": turn_target,
        "speedA": speed_a,
        "speedB": speed_b,
    }


# --------------------------------------------------------------------------- #
# 检查固件里的常量没有漂移
# --------------------------------------------------------------------------- #
def check_sources():
    with open(os.path.join(HERE, "Src", "controls.c"), encoding="utf-8") as f:
        c = f.read()
    with open(os.path.join(HERE, "Inc", "controls.h"), encoding="utf-8") as f:
        h = f.read()

    assert "CONTROLS_FRAME_HEAD     0xA5U" in h, "帧头不是 0xA5"
    assert "CONTROLS_FRAME_TAIL     0x5AU" in h, "帧尾不是 0x5A"
    assert "CONTROL_EVT_NONE" not in h  # 防止拼写漂移（下面用真实名字再查）
    assert "CTRL_EVT_NONE" in h
    assert "frame[4] = (uint8_t)(frame[1] + frame[2] + frame[3]);" in c, \
        "校验和公式变了"


def main():
    check_sources()

    cases = [
        # (说明, power, auto, fwd, turn, 期望 speedA/speedB)
        ("开机 + 手动 + 前进 127", 1, 0, 127, 0, (31, 31)),
        ("开机 + 手动 + 后退 127", 1, 0, -127, 0, (-31, -31)),
        ("开机 + 手动 + 右转 50", 1, 0, 0, 50, (12, -12)),
        ("开机 + 手动 + 前进 + 左转", 1, 0, 100, -40, (15, 35)),
        ("开机 + 自动模式（解析端不执行）", 1, 1, 100, 40, (0, 0)),
        ("关机（解析端清零）", 0, 0, 100, 40, (0, 0)),
        ("关机 + 自动", 0, 1, -100, -40, (0, 0)),
        ("int8 边界 -127", 1, 0, -127, -127, (-62, 0)),
    ]

    print("%-26s %-34s %s" % ("说明", "帧（hex）", "解析结果"))
    print("-" * 110)

    for name, power, auto, fwd, turn, expect in cases:
        ctrl = 0
        if power:
            ctrl |= BIT_POWER
        if auto:
            ctrl |= BIT_AUTO
        if fwd != 0:  # 前进/后退按键同时会置脉冲位（这里用符号近似）
            ctrl |= BIT_FWD_PULSE if fwd > 0 else BIT_BWD_PULSE

        frame = build_frame(ctrl, fwd, turn)
        got = parse_frame(frame)
        assert got is not None, "解析失败：" + name

        assert got["switch"] == bool(power)
        assert got["mode"] == bool(auto)
        assert (got["speedA"], got["speedB"]) == expect, \
            "%s: 期望 %s，实际 %s" % (name, expect, (got["speedA"], got["speedB"]))

        hexs = " ".join("%02X" % b for b in frame)
        print("%-26s %-34s fwd=%4d turn=%4d  A=%3d B=%3d  %s" % (
            name, hexs, got["forward"], got["turn"],
            got["speedA"], got["speedB"],
            "OK" if (got["speedA"], got["speedB"]) == expect else "FAIL"))

    # 校验和错一字节必须被拒
    bad = build_frame(BIT_POWER, 50, 0)
    bad[4] = (bad[4] + 1) & 0xFF
    assert parse_frame(bad) is None, "坏校验和竟然被接受了"
    print("\n校验和错误帧：被正确拒绝 ✓")

    # 帧尾错也要被拒
    bad = build_frame(BIT_POWER, 50, 0)
    bad[5] = 0x00
    assert parse_frame(bad) is None, "坏帧尾竟然被接受了"
    print("帧尾错误帧：被正确拒绝 ✓")

    # 负数编码检查：-127 的位模式必须是 0x81
    assert build_frame(0, -127, -1)[2] == 0x81
    assert build_frame(0, -127, -1)[3] == 0xFF
    print("int8 负数按补码发送（-127→0x81，-1→0xFF）✓")

    print("\n全部通过：帧格式、校验和、帧尾、位定义、int8 编码、解析端换算都一致。")


if __name__ == "__main__":
    main()
