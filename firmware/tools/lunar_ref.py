#!/usr/bin/env python3
"""历法参考实现（python 侧）—— 模拟屏渲染器用。

与固件 C 版（firmware/src/cal/cal.c）**同源**：
  农历：查同一张表（tools/lunar_data.txt，vendor 自 zhdate）
  节气：寿星公式（与 inksight 的 solar_terms.py 同源同精度）

固件 C 版与本文件的输出由 tools/check_cal.py 与 zhdate 对照校验。
"""
import datetime
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORKSPACE = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(WORKSPACE), "vendor"))

# ---- 农历表（与固件同一份数据）----
_CODES = []
_YEARS = []
_section = None
for _ln in open(os.path.join(HERE, "lunar_data.txt"), encoding="utf-8"):
    _ln = _ln.strip()
    if not _ln:
        continue
    if _ln.startswith("#yearcode"):
        _section = "code"
        continue
    if _ln.startswith("#newyear"):
        _section = "year"
        continue
    if _ln.startswith("#"):
        continue
    for _tok in _ln.split():
        (_CODES if _section == "code" else _YEARS).append(int(_tok))

MONTH_NAME = ["正月", "二月", "三月", "四月", "五月", "六月",
              "七月", "八月", "九月", "十月", "冬月", "腊月"]
DAY_NAME = ["", "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
            "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
            "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十"]


def _decode(code):
    days = []
    for i in range(12):
        days.append(30 if (code >> (15 - i)) & 1 else 29)
    leap = code & 0xF
    if leap:
        days.insert(leap, 30 if (code >> 16) & 1 else 29)
    return days


def to_lunar(dt):
    """返回 (月号, 日号, 是否闰月, 月名, 日名)"""
    y = dt.year
    idx = y - 1900
    ny = _YEARS[idx]
    offset = (dt - datetime.datetime(ny // 10000, (ny // 100) % 100, ny % 100)).days
    ly = y
    if offset < 0:
        ly = y - 1
        offset += sum(_decode(_CODES[ly - 1900]))
    days = _decode(_CODES[ly - 1900])
    acc = 0
    pos = 0
    for pos in range(len(days)):
        acc += days[pos]
        if offset + 1 <= acc:
            break
    month = pos + 1
    day = days[pos] - (acc - offset) + 1
    leap_num = _CODES[ly - 1900] & 0xF
    if leap_num == 0 or month <= leap_num:
        lmonth = month
    else:
        lmonth = month - 1
    is_leap = 1 if (leap_num != 0 and month == leap_num + 1) else 0
    return lmonth, day, is_leap, MONTH_NAME[lmonth - 1], DAY_NAME[day]


# ---- 二十四节气：寿星公式（21 世纪常数，与 inksight solar_terms.py 同源）----
TERM_C = [
    ("小寒", 1, 5.4055), ("大寒", 1, 20.12), ("立春", 2, 3.87), ("雨水", 2, 18.73),
    ("惊蛰", 3, 5.63), ("春分", 3, 20.646), ("清明", 4, 4.81), ("谷雨", 4, 20.1),
    ("立夏", 5, 5.52), ("小满", 5, 21.04), ("芒种", 6, 5.678), ("夏至", 6, 21.37),
    ("小暑", 7, 7.108), ("大暑", 7, 22.83), ("立秋", 8, 7.5), ("处暑", 8, 23.13),
    ("白露", 9, 7.646), ("秋分", 9, 23.042), ("寒露", 10, 8.318), ("霜降", 10, 23.438),
    ("立冬", 11, 7.438), ("小雪", 11, 22.36), ("大雪", 12, 7.18), ("冬至", 12, 21.94),
]


def _days_in_month(y, m):
    import calendar
    return calendar.monthrange(y, m)[1]


def term_date(year, idx):
    name, month, c = TERM_C[idx]
    y = year % 100
    day = int(y * 0.2422 + c) - int((y - 1) / 4)
    day = max(1, min(day, _days_in_month(year, month)))
    return datetime.date(year, month, day)


def current_term(dt):
    """返回 (当前节气名 or None, 下一个节气名, 距下一个节气的天数)"""
    today = datetime.date(dt.year, dt.month, dt.day)
    for i in range(24):
        if term_date(dt.year, i) == today:
            return TERM_C[i][0], TERM_C[(i + 1) % 24][0], 0
    best = None
    best_delta = 999
    for i in range(24):
        td = term_date(dt.year, i)
        delta = (today - td).days
        if delta > 0 and delta < best_delta:
            best_delta = delta
            best = i
    nxt = (best + 1) % 24
    left = (term_date(dt.year, nxt) - today).days
    return None, TERM_C[nxt][0], left
