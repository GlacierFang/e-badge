#!/usr/bin/env python3
"""校验固件历法模块与 zhdate（inksight 用的农历库）一致。

用法:
    gcc -Wall -Wextra -Werror -std=c11 -I firmware/src \
        firmware/src/cal/cal.c firmware/test/host/test_cal.c -o /tmp/test_cal
    python3 firmware/tools/check_cal.py

zhdate 从工作区 vendor/ 里取（不联网）。
固件输出: YYYY-MM-DD 农历月 农历日 是否闰 节气下标 距节气天数 日名
"""
import datetime
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), "vendor"))

try:
    from zhdate import ZhDate
except Exception as e:
    print("找不到 zhdate（%s），跳过对照" % e)
    sys.exit(0)

BIN = "/tmp/test_cal"
if not os.path.exists(BIN):
    print("先编译 test_cal 再跑本脚本")
    sys.exit(1)

MONTH_MAP = {"正": 1, "二": 2, "三": 3, "四": 4, "五": 5, "六": 6, "七": 7,
             "八": 8, "九": 9, "十": 10, "十一": 11, "十二": 12,
             "冬": 11, "腊": 12}


def ref(y, m, d):
    """zhdate 的标准答案：(农历月号, 农历日, 是否闰月) —— 直接用它的属性，不解析中文串"""
    z = ZhDate.from_datetime(datetime.datetime(y, m, d))
    return z.lunar_month, z.lunar_day, (1 if z.leap_month else 0)


def main():
    out = subprocess.check_output([BIN, "2020", "2030"]).decode()
    bad = 0
    checked = 0
    for ln in out.strip().split(chr(10)):
        p = ln.split()
        if len(p) < 7 or p[1] == "NA":
            continue
        y, m, d = [int(v) for v in p[0].split("-")]
        lm, ld, leap = int(p[1]), int(p[2]), int(p[3])
        rm, rd, rleap = ref(y, m, d)
        checked += 1
        if (lm, ld, leap) != (rm, rd, rleap):
            bad += 1
            if bad <= 12:
                print("MISMATCH %04d-%02d-%02d  固件=%d月%d日(闰%d)  参考=%d月%d日(闰%d)"
                      % (y, m, d, lm, ld, leap, rm, rd, rleap))
    print("对照 %d 天，不一致 %d 天" % (checked, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
