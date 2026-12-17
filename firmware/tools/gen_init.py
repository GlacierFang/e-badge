#!/usr/bin/env python3
"""从屏厂参考文档生成 GC9A01 初始化序列 C 数组。

源文件: docs/参考文档/1.28寸初始化HSD+GC9A01.txt
输出:   firmware/src/hal/gc9a01_init.h

用法（在仓库根执行）:
    python3 firmware/tools/gen_init.py            # 生成
    python3 firmware/tools/gen_init.py --check    # CI 校验：与仓库内文件一致才退出 0
"""
import re
import io
import os
import sys

SRC = "docs/参考文档/1.28寸初始化HSD+GC9A01.txt"
OUT = "firmware/src/hal/gc9a01_init.h"


def parse():
    txt = io.open(SRC, encoding="utf-8", errors="replace").read()
    tokens = re.findall(r"(WriteCom|WriteData)\(\s*(0x[0-9A-Fa-f]+)\s*\)", txt)
    out = []
    i = 0
    while i < len(tokens):
        kind, val = tokens[i]
        if kind == "WriteCom":
            cmd = int(val, 16)
            data = []
            j = i + 1
            while j < len(tokens) and tokens[j][0] == "WriteData":
                data.append(int(tokens[j][1], 16))
                j += 1
            out.append((cmd, data))
            i = j
        else:
            i += 1
    return out


def render(cmds):
    body = []
    for cmd, data in cmds:
        body.append("    0x%02X, 0x%02X," % (cmd, len(data)))
        for d in data:
            body.append("    0x%02X," % d)
    hdr = [
        "/* GC9A01 初始化序列 —— 自动生成，勿手改。",
        " * 源文件: docs/参考文档/1.28寸初始化HSD+GC9A01.txt",
        " * 生成器: firmware/tools/gen_init.py   （改源文件后重跑）",
        " * 格式: cmd, len, data...   len=0 表示该命令无数据",
        " */",
        "#ifndef GC9A01_INIT_H",
        "#define GC9A01_INIT_H",
        "#include <stdint.h>",
        "",
        "static const uint8_t gc9a01_init_seq[] = {",
    ] + body + [
        "};",
        "",
        "#define GC9A01_INIT_SEQ_LEN (int)(sizeof(gc9a01_init_seq) / sizeof(gc9a01_init_seq[0]))",
        "",
        "#endif",
        "",
    ]
    return "\n".join(hdr)


def main():
    cmds = parse()
    text = render(cmds)
    if "--check" in sys.argv:
        cur = io.open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if cur != text:
            print("生成文件与源文件不一致：重跑 python3 firmware/tools/gen_init.py")
            return 1
        print("GC9A01 初始化序列与源文件一致（%d 条命令）" % len(cmds))
        return 0
    io.open(OUT, "w", encoding="utf-8").write(text)
    print("已生成 %s：%d 条命令，%d 字节" % (OUT, len(cmds), sum(2 + len(d) for _, d in cmds)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
