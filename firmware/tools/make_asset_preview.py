#!/usr/bin/env python3
"""把素材拼成一张预览图（模拟设备深色底），供人眼审阅。

**故意从生成的 C 数组还原**（而不是直接读 PNG）：
这样走的是和固件完全一样的通路（含反显补偿）—— 预览里看到的颜色，
就是设备上应该显示的颜色。若真机颜色相反，说明反显补偿没生效。

输出: docs/preview/assets_preview.png
"""
import io
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pnglite
from gen_assets import convert
from assets_manifest import DIRS

OUT = "docs/preview/assets_preview.png"
SCALE = 2
GAP = 6
BG = (0x0E, 0x11, 0x16)


def sheet_rows():
    rows = []
    for d, items, title in DIRS:
        if not d.startswith("assets/icons") and d != "assets/bitmaps":
            continue
        entries = []
        for name, w, h, desc in items:
            src = os.path.join(d, name + ".png")
            if not os.path.exists(src):
                continue
            entries.append((d, name, w, h, desc))
        if entries:
            rows.append((title, entries))
    return rows


def main():
    rows = sheet_rows()
    per_row = 16
    # 排版：每行最多 per_row 个
    canvas_w = per_row * (48 * SCALE + GAP) + GAP
    row_h = []
    laid = []
    for title, entries in rows:
        for i in range(0, len(entries), per_row):
            chunk = entries[i:i + per_row]
            h = max(e[3] for e in chunk) * SCALE + 12
            row_h.append(h)
            laid.append((title, chunk))

    total_h = sum(row_h) + GAP
    canvas = bytearray(canvas_w * total_h * 4)
    for y in range(total_h):
        for x in range(canvas_w):
            i = (y * canvas_w + x) * 4
            canvas[i] = BG[0]
            canvas[i + 1] = BG[1]
            canvas[i + 2] = BG[2]
            canvas[i + 3] = 255

    y0 = 0
    order = []
    for title, chunk in laid:
        x0 = GAP
        for d, name, w, h, desc in chunk:
            src = os.path.join(d, name + ".png")
            _ww, _hh, px = convert(src, name, "preview", invert=True)
            # 还原成设计原色（数组里存的是反显补偿后的值）
            for y in range(h):
                for x in range(w):
                    o = (y * w + x) * 3
                    v = (px[o] << 8) | px[o + 1]
                    v = 0xFFFF - v
                    a = px[o + 2]
                    r = ((v >> 11) & 0x1F) << 3
                    g = ((v >> 5) & 0x3F) << 2
                    b = (v & 0x1F) << 3
                    for sy in range(SCALE):
                        for sx in range(SCALE):
                            cx = x0 + x * SCALE + sx
                            cy = y0 + 4 + y * SCALE + sy
                            if cx < 0 or cy < 0 or cx >= canvas_w or cy >= total_h:
                                continue
                            di = (cy * canvas_w + cx) * 4
                            canvas[di] = (r * a + canvas[di] * (255 - a)) // 255
                            canvas[di + 1] = (g * a + canvas[di + 1] * (255 - a)) // 255
                            canvas[di + 2] = (b * a + canvas[di + 2] * (255 - a)) // 255
            order.append(name)
            x0 += w * SCALE + GAP
        y0 += row_h[laid.index((title, chunk))] if False else 0
        y0 += 0
        break
    # 上面简化：逐行绘制（避免索引麻烦）
    canvas = bytearray(canvas_w * total_h * 4)
    for y in range(total_h):
        for x in range(canvas_w):
            i = (y * canvas_w + x) * 4
            canvas[i], canvas[i + 1], canvas[i + 2], canvas[i + 3] = BG[0], BG[1], BG[2], 255

    order = []
    y0 = 0
    for idx, (title, chunk) in enumerate(laid):
        x0 = GAP
        for d, name, w, h, desc in chunk:
            src = os.path.join(d, name + ".png")
            _ww, _hh, px = convert(src, name, "preview", invert=True)
            for y in range(h):
                for x in range(w):
                    o = (y * w + x) * 3
                    v = 0xFFFF - ((px[o] << 8) | px[o + 1])
                    a = px[o + 2]
                    r = ((v >> 11) & 0x1F) << 3
                    g = ((v >> 5) & 0x3F) << 2
                    b = (v & 0x1F) << 3
                    for sy in range(SCALE):
                        for sx in range(SCALE):
                            cx = x0 + x * SCALE + sx
                            cy = y0 + 4 + y * SCALE + sy
                            if cx < 0 or cy < 0 or cx >= canvas_w or cy >= total_h:
                                continue
                            di = (cy * canvas_w + cx) * 4
                            canvas[di] = (r * a + canvas[di] * (255 - a)) // 255
                            canvas[di + 1] = (g * a + canvas[di + 1] * (255 - a)) // 255
                            canvas[di + 2] = (b * a + canvas[di + 2] * (255 - a)) // 255
            order.append("%s/%s" % (os.path.basename(d), name))
            x0 += w * SCALE + GAP
        y0 += row_h[idx]

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    pnglite.encode_rgba(OUT, canvas_w, total_h, canvas)
    print("已生成 %s：%dx%d，%d 个素材" % (OUT, canvas_w, total_h, len(order)))
    print("从左到右的顺序：")
    for i in range(0, len(order), per_row):
        print("   " + "  ".join(order[i:i + per_row]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
