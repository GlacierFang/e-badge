#!/usr/bin/env python3
"""把 16x16 汉字子集渲染成预览 PNG（给人眼看）。

本机没有 ImageMagick / PIL / SVG 渲染器 —— 用 zlib 自己写一个 8 位灰度 PNG。
输出: docs/preview/cjk16_preview.png
"""
import io
import os
import re
import struct
import sys
import zlib

SRC = "firmware/src/res/font_cjk16.h"
OUT = "docs/preview/cjk16_preview.png"
SCALE = 3
COLS = 14


def parse_header(path):
    s = io.open(path, encoding="utf-8").read()
    rows = re.findall(r"\{ 0x([0-9A-Fa-f]{4}), \{ ([^}]*) \} \},  /\* (.) \*/", s)
    out = []
    for cp, bits, ch in rows:
        vals = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", bits)]
        out.append((int(cp, 16), vals, ch))
    return out


def png_gray(width, height, pixels):
    """pixels: list of rows, each row list of 0..255"""
    raw = b""
    for row in pixels:
        raw += b"\x00" + bytes(row)
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    glyphs = parse_header(SRC)
    gw, gh = 16 * SCALE, 16 * SCALE
    rows_n = (len(glyphs) + COLS - 1) // COLS
    width = COLS * (gw + 4)
    height = rows_n * (gh + 4)
    canvas = [[255] * width for _ in range(height)]

    for i, (cp, bits, ch) in enumerate(glyphs):
        r, c = divmod(i, COLS)
        ox = c * (gw + 4) + 2
        oy = r * (gh + 4) + 2
        for y in range(16):
            b0 = bits[y * 2]
            b1 = bits[y * 2 + 1]
            for x in range(16):
                byte = b0 if x < 8 else b1
                bit = (byte >> (7 - (x & 7))) & 1
                v = 0 if bit else 255
                for sy in range(SCALE):
                    for sx in range(SCALE):
                        canvas[oy + y * SCALE + sy][ox + x * SCALE + sx] = v

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(png_gray(width, height, canvas))
    order = "".join(ch for _, _, ch in glyphs)
    print("已生成 %s：%d 字，%dx%d" % (OUT, len(glyphs), width, height))
    print("字序（逐行 %d 个）:" % COLS)
    for i in range(0, len(order), COLS):
        print("   " + order[i:i + COLS])
    return 0


if __name__ == "__main__":
    sys.exit(main())
