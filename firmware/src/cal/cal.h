/* 历法：农历换算 + 二十四节气（纯本地，不联网）
 *
 * 农历：查 1900..2100 的年份码表（vendor 自 zhdate，见 tools/lunar_data.txt）
 * 节气：寿星公式（21 世纪常数），误差 ±1 天 —— 与 inksight 的 solar_terms.py 同源同精度
 */
#ifndef CAL_H
#define CAL_H

#include <stdint.h>

typedef struct {
    int month;      /* 农历月 1..12 */
    int day;        /* 农历日 1..30 */
    int leap;       /* 1 = 闰月 */
    const char *name;  /* 月名：正月/二月/.../冬月/腊月 */
    const char *day_name; /* 日名：初一/初二/.../三十 */
} cal_lunar_t;

typedef struct {
    int month;      /* 公历月 1..12 */
    int day;        /* 公历日 1..31 */
    int weekday;    /* 0=周日 */
} cal_date_t;

/* 公历 -> 农历；年份超出 1900..2100 返回 -1 */
int cal_to_lunar(int y, int m, int d, cal_lunar_t *out);

/* 节气：返回该年 24 个节气的（公历月, 公历日）下标 i 对应名称 */
const char *cal_term_name(int idx);
/* 今天的节气：
 *   cur_idx  >=0 表示今天正好是节气（索引见 cal_term_name）
 *   cur_idx  <0  表示今天不是节气
 *   next_idx 下一个节气的索引
 *   days_left 距下一个节气还有几天
 */
void cal_current_term(int y, int m, int d, int *cur_idx, int *next_idx, int *days_left);

/* 该公历日期是星期几（0=周日） */
int cal_weekday(int y, int m, int d);

#endif /* CAL_H */
