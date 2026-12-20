#!/usr/bin/env python3
"""把 tabBar 图标改色（只改像素颜色，不动物形）。

为什么需要：
    原来的图标是给**深色**主题做的（未选 #8E919B / 已选 #FFC24B）。
    App 换成浅底马卡龙配色后，灰色图标在白底上偏淡、琥珀色在白底上
    「选中感」不足，所以按新配色重上色。

    图形本身完全不动 —— 只把不透明像素的 RGB 换成目标色，alpha 保持原样。

用法（在仓库根执行）：
    python3 app/tools/recolor_tab_icons.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "firmware", "tools"))
import pnglite  # noqa: E402

TAB_DIR = os.path.join(REPO, "app", "static", "icons", "tab")

# 新配色（马卡龙浅底）
OFF_COLOR = (0xA8, 0xA0, 0xB6)   # 未选中：浅灰紫
ON_COLOR = (0xD9, 0x98, 0x2C)    # 已选中：深奶油黄（白底上要够深才看得清）


def recolor(path, color):
    w, h, rgba = pnglite.decode(path)
    out = bytearray(rgba)
    for i in range(w * h):
        if out[i * 4 + 3] == 0:      # 透明像素不动
            continue
        out[i * 4 + 0] = color[0]
        out[i * 4 + 1] = color[1]
        out[i * 4 + 2] = color[2]
    pnglite.encode_rgba(path, w, h, bytes(out))


def main():
    if not os.path.isdir(TAB_DIR):
        print("找不到 tab 图标目录：%s" % TAB_DIR)
        return 1
    n = 0
    for f in sorted(os.listdir(TAB_DIR)):
        if not f.endswith(".png"):
            continue
        p = os.path.join(TAB_DIR, f)
        color = ON_COLOR if f.endswith("_on.png") else OFF_COLOR
        recolor(p, color)
        print("ok   %-22s -> #%02X%02X%02X" % (f, color[0], color[1], color[2]))
        n += 1
    print("")
    print("已改色 %d 个 tab 图标" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())
