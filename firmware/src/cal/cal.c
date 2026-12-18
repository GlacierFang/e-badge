#include "cal.h"
#include "lunar_table.h"

#include <string.h>

/* ---------------- 农历 ---------------- */
static const char *LUNAR_MONTH_NAME[12] = {
    "正月", "二月", "三月", "四月", "五月", "六月",
    "七月", "八月", "九月", "十月", "冬月", "腊月",
};

static const char *LUNAR_DAY_NAME[31] = {
    "", "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
    "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
    "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十",
};

/* 解析年度农历码 -> 每月天数（闰月已嵌入其位置），返回月数 12 或 13 */
static int decode_month_days(int ly, int *days)
{
    uint32_t code = lunar_yearcode[ly - LUNAR_FIRST_YEAR];
    int n = 0;
    /* 月序是**高位在前**：正月=bit15，二月=bit14 …… 腊月=bit4
     * （zhdate 用 insert(0) 反着建表，等价于此） */
    for (int i = 0; i < 12; i++) {
        days[n++] = ((code >> (15 - i)) & 1) ? 30 : 29;
    }
    int leap = (int)(code & 0xf);
    if (leap) {
        int leap_days = (code >> 16) ? 30 : 29;
        for (int i = n; i > leap; i--) days[i] = days[i - 1];
        days[leap] = leap_days;
        n++;
    }
    return n;
}

/* 公历 -> 天数（Howard Hinnant 算法） */
static long long days_from_civil(int y, int m, int d)
{
    y -= (m <= 2);
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

int cal_to_lunar(int y, int m, int d, cal_lunar_t *out)
{
    if (y < LUNAR_FIRST_YEAR || y > LUNAR_LAST_YEAR) return -1;
    if (m < 1 || m > 12 || d < 1 || d > 31) return -1;

    /* 所属农历年：正月初一之前算上一年 */
    int ly = y;
    uint32_t ny = lunar_newyear[ly - LUNAR_FIRST_YEAR];
    int ny_m = (int)(ny / 100) % 100;
    int ny_d = (int)(ny % 100);
    long long offset = days_from_civil(y, m, d) - days_from_civil(y, ny_m, ny_d);
    if (offset < 0) {
        /* 正月初一之前属于上一个农历年：加上上一个农历年的总天数 */
        ly = y - 1;
        if (ly < LUNAR_FIRST_YEAR) return -1;
        int pdays[13];
        int pn = decode_month_days(ly, pdays);
        int plen = 0;
        for (int i = 0; i < pn; i++) plen += pdays[i];
        offset += plen;
    }

    int days[13];
    int n = decode_month_days(ly, days);

    /* 累加定位：第一个满足 acc >= offset+1 的月 */
    int acc = 0, pos = 0;
    for (pos = 0; pos < n; pos++) {
        acc += days[pos];
        if (offset + 1 <= acc) break;
    }
    if (pos >= n) return -1;

    int month = pos + 1;
    int lunar_day = days[pos] - (acc - (int)offset) + 1;

    uint32_t code = lunar_yearcode[ly - LUNAR_FIRST_YEAR];
    int leap_num = (int)(code & 0xf);
    int lmonth, is_leap = 0;
    if (leap_num == 0 || month <= leap_num) {
        lmonth = month;
    } else {
        lmonth = month - 1;
    }
    if (leap_num != 0 && month == leap_num + 1) is_leap = 1;

    out->month = lmonth;
    out->day = lunar_day;
    out->leap = is_leap;
    out->name = LUNAR_MONTH_NAME[lmonth - 1];
    out->day_name = (lunar_day >= 1 && lunar_day <= 30) ? LUNAR_DAY_NAME[lunar_day] : "";
    return 0;
}

/* ---------------- 二十四节气（寿星公式） ---------------- */
/* 顺序：从小寒开始，一年 24 个 */
static const char *TERM_NAMES[24] = {
    "小寒", "大寒", "立春", "雨水", "惊蛰", "春分",
    "清明", "谷雨", "立夏", "小满", "芒种", "夏至",
    "小暑", "大暑", "立秋", "处暑", "白露", "秋分",
    "寒露", "霜降", "立冬", "小雪", "大雪", "冬至",
};
/* 对应公历月（1..12） */
static const int TERM_MONTH[24] = {
    1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12,
};
/* 寿星公式常数 C（21 世纪） */
static const float TERM_C[24] = {
    5.4055f, 20.12f, 3.87f, 18.73f, 5.63f, 20.646f,
    4.81f, 20.1f, 5.52f, 21.04f, 5.678f, 21.37f,
    7.108f, 22.83f, 7.5f, 23.13f, 7.646f, 23.042f,
    8.318f, 23.438f, 7.438f, 22.36f, 7.18f, 21.94f,
};

static int days_in_month(int y, int m)
{
    static const int d[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2) {
        int leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
        return leap ? 29 : 28;
    }
    return d[m];
}

static void term_date(int year, int idx, int *out_m, int *out_d)
{
    int y = year % 100;
    int c = (int)(y * 0.2422f + TERM_C[idx]);
    int day = c - ((y - 1) / 4);
    int m = TERM_MONTH[idx];
    int dim = days_in_month(year, m);
    if (day < 1) day = 1;
    if (day > dim) day = dim;
    *out_m = m;
    *out_d = day;
}

const char *cal_term_name(int idx)
{
    if (idx < 0 || idx >= 24) return "";
    return TERM_NAMES[idx];
}

void cal_current_term(int y, int m, int d, int *cur_idx, int *next_idx, int *days_left)
{
    *cur_idx = -1;
    *next_idx = 0;
    *days_left = 0;
    /* 找最近的节气（今天之前 7 天内算"上一个"，今天算"今日"） */
    int best = -1;
    int best_delta = 999;
    for (int i = 0; i < 24; i++) {
        int tm, td;
        term_date(y, i, &tm, &td);
        int delta = (m - tm) * 31 + (d - td);   /* 近似天数差 */
        if (delta == 0) {
            *cur_idx = i;
            *next_idx = (i + 1) % 24;
            *days_left = 0;
            return;
        }
        if (delta > 0 && delta < best_delta) {
            best_delta = delta;
            best = i;
        }
    }
    /* best = 最近刚过的节气；下一个节气是 best+1（跨年时循环） */
    int next = (best + 1) % 24;
    *next_idx = next;
    int nm, nd;
    term_date(y, next, &nm, &nd);
    int left = (nm - m) * 31 + (nd - d);
    if (left < 0) left += 372;
    *days_left = left;
}

/* ---------------- 星期 ---------------- */
int cal_weekday(int y, int m, int d)
{
    /* Zeller 公式 */
    int yy = y;
    if (m < 3) {
        m += 12;
        yy--;
    }
    int k = yy % 100;
    int j = yy / 100;
    int h = (d + (13 * (m + 1)) / 5 + k + k / 4 + j / 4 + 5 * j) % 7;
    /* h: 0=周六, 1=周日, 2=周一 ... */
    return (h + 6) % 7;
}
