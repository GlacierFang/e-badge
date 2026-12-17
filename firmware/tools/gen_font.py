#!/usr/bin/env python3
"""从屏厂 lcdfont.h 抽取 ASCII 点阵字库，生成固件用的 C 数组。

源文件: docs/参考文档/lcdfont.h
输出:   firmware/src/gfx/fonts.h

用法（在仓库根执行）:
    python3 firmware/tools/gen_font.py
    python3 firmware/tools/gen_font.py --check     # CI 校验

为什么只抽 ASCII:
    lcdfont.h 里有四档纯 ASCII（6x12 / 8x16 / 12x24 / 16x32），直接可用；
    它**不含汉字** —— 汉字走「App 生成字模下发」（见 docs/03-产品与界面设计.md 4 节）。
"""
import re
import io
import os
import sys

SRC = "docs/参考文档/lcdfont.h"
OUT = "firmware/src/gfx/fonts.h"

# 数组名 -> (宽, 高)
FONTS = {
    "ascii_1206": (6, 12),
    "ascii_1608": (8, 16),
    "ascii_2412": (12, 24),
    "ascii_3216": (16, 32),
}


def parse():
    txt = io.open(SRC, encoding="utf-8", errors="replace").read()
    out = {}
    for name, (w, h) in FONTS.items():
        row_bytes = (w + 7) // 8
        bpc = row_bytes * h
        pat = re.escape(name) + r"\[(\d*)\]\[(\d+)\]\s*=\s*\{"
        m = re.search(pat, txt)
        if not m:
            raise SystemExit("源文件里找不到数组 " + name)
        declared = m.group(1)
        src_bpc = int(m.group(2))
        if src_bpc != bpc:
            raise SystemExit("%s 每字字节数不符：源 %d 期望 %d" % (name, src_bpc, bpc))
        body = txt[m.end():]
        end = body.index("};")
        body = body[:end]
        chars = re.findall(r"\{([^}]*)\}", body)
        count = len(chars)
        if declared and int(declared) != count:
            raise SystemExit("%s 数量不符：声明 %s 实际 %d" % (name, declared, count))
        data = []
        for c in chars:
            vals = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]+)", c)]
            if len(vals) != bpc:
                raise SystemExit("%s 有字字节数不符：期望 %d" % (name, bpc))
            data.extend(vals)
        out[name] = (w, h, bpc, data)
    return out


def render(fonts):
    hdr = [
        "/* ASCII 点阵字库 —— 自动生成，勿手改。",
        " * 源文件: docs/参考文档/lcdfont.h",
        " * 生成器: firmware/tools/gen_font.py   （改源文件后重跑）",
        " * 每字 1bpp 竖排：bit7 = 最左像素，bit0 = 最右；每行 ceil(w/8) 字节。",
        " */",
        "#ifndef FONTS_H",
        "#define FONTS_H",
        "#include <stdint.h>",
        "",
    ]
    body = []
    for name, (w, h, bpc, data) in fonts.items():
        body.append("/* %dx%d, %d 字节/字, %d 字 */" % (w, h, bpc, len(data) // bpc))
        body.append("static const uint8_t font_%s[%d] = {" % (name, len(data)))
        for i in range(0, len(data), 12):
            body.append("    " + ", ".join("0x%02X" % b for b in data[i:i + 12]) + ",")
        body.append("};")
        body.append("")
    tail = ["#endif", ""]
    return "\n".join(hdr + body + tail)


def main():
    fonts = parse()
    text = render(fonts)
    if "--check" in sys.argv:
        cur = io.open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if cur != text:
            print("字库生成文件与源文件不一致：重跑 python3 firmware/tools/gen_font.py")
            return 1
        print("ASCII 字库与源文件一致（%d 档）" % len(fonts))
        return 0
    io.open(OUT, "w", encoding="utf-8").write(text)
    total = sum(len(d) for _, _, _, d in fonts.values())
    print("已生成 %s：%d 档，合计 %d 字节" % (OUT, len(fonts), total))
    return 0


if __name__ == "__main__":
    sys.exit(main())
