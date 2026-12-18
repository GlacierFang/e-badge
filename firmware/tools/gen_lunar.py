#!/usr/bin/env python3
"""把 tools/lunar_data.txt（vendor 自 zhdate）转成固件用的 C 数组。

输出: firmware/src/cal/lunar_table.h
用法:
    python3 firmware/tools/gen_lunar.py
    python3 firmware/tools/gen_lunar.py --check    # CI 校验
"""
import io
import os
import sys

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lunar_data.txt")
OUT = "firmware/src/cal/lunar_table.h"


def load():
    codes, years = [], []
    section = None
    for ln in io.open(DATA, encoding="utf-8"):
        ln = ln.strip()
        if not ln or ln.startswith("#"):
            if ln.startswith("#yearcode"):
                section = "code"
            elif ln.startswith("#newyear"):
                section = "year"
            continue
        for tok in ln.split():
            if section == "code":
                codes.append(int(tok))
            elif section == "year":
                years.append(int(tok))
    return codes, years


def render(codes, years):
    L = []
    L.append("/* 农历数据表 —— 自动生成，勿手改。")
    L.append(" * 源文件: firmware/tools/lunar_data.txt（vendor 自 zhdate 0.1，MIT）")
    L.append(" * 生成器: firmware/tools/gen_lunar.py")
    L.append(" * 覆盖 1900..2100（201 年）")
    L.append(" */")
    L.append("#ifndef LUNAR_TABLE_H")
    L.append("#define LUNAR_TABLE_H")
    L.append("#include <stdint.h>")
    L.append("")
    L.append("#define LUNAR_FIRST_YEAR 1900")
    L.append("#define LUNAR_LAST_YEAR  2100")
    L.append("")
    L.append("/* 每年一个码（17 位）：bit15..12 十二个月大小(1=30,0=29)；bit3..0 闰月月份(0=无闰月)；bit16 闰月天数(1=30,0=29) */")
    L.append("static const uint32_t lunar_yearcode[%d] = {" % len(codes))
    for k in range(0, len(codes), 10):
        L.append("    " + ", ".join(str(c) for c in codes[k:k+10]) + ",")
    L.append("};")
    L.append("")
    L.append("/* 每年正月初一的公历日期（packed: YYYYMMDD） */")
    L.append("static const uint32_t lunar_newyear[%d] = {" % len(years))
    for k in range(0, len(years), 10):
        L.append("    " + ", ".join("%dU" % y for y in years[k:k+10]) + ",")
    L.append("};")
    L.append("")
    L.append("#endif")
    L.append("")
    return "\n".join(L)


def main():
    codes, years = load()
    if len(codes) != 201 or len(years) != 201:
        print("数据表异常：codes=%d years=%d" % (len(codes), len(years)))
        return 1
    text = render(codes, years)
    if "--check" in sys.argv:
        cur = io.open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if cur != text:
            print("农历表生成物与源数据不一致：重跑 python3 firmware/tools/gen_lunar.py")
            return 1
        print("农历表与源数据一致（%d 年）" % len(codes))
        return 0
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    io.open(OUT, "w", encoding="utf-8").write(text)
    print("已生成 %s：%d 年" % (OUT, len(codes)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
