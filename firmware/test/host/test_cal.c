/* 历法模块 —— 主机侧校验程序
 *
 * 逐日输出农历，交给 tools/check_cal.py 与 zhdate（inksight 用的那个库）对照。
 * 输出格式: YYYY-MM-DD lunar_m lunar_d leap term_idx term_days_left
 */
#include "../../src/cal/cal.h"
#include <stdio.h>
#include <stdlib.h>

static int days_in_month(int y, int m)
{
    static const int d[13] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    if (m == 2) {
        int leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
        return leap ? 29 : 28;
    }
    return d[m];
}

int main(int argc, char **argv)
{
    int y0 = (argc > 1) ? atoi(argv[1]) : 2020;
    int y1 = (argc > 2) ? atoi(argv[2]) : 2030;

    for (int y = y0; y <= y1; y++) {
        for (int m = 1; m <= 12; m++) {
            int dim = days_in_month(y, m);
            for (int d = 1; d <= dim; d++) {
                cal_lunar_t l;
                int idx, next_idx, left;
                cal_current_term(y, m, d, &idx, &next_idx, &left);
                if (cal_to_lunar(y, m, d, &l) != 0) {
                    printf("%04d-%02d-%02d NA NA NA %d %d\n", y, m, d, idx, left);
                } else {
                    printf("%04d-%02d-%02d %d %d %d %d %d %s\n",
                           y, m, d, l.month, l.day, l.leap, idx, left, l.day_name);
                }
            }
        }
    }
    return 0;
}
