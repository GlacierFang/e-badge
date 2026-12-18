/* 字库覆盖抽查 —— 确认常用中文都能查到（主机侧，秒级）
 *
 * 注意：UTF-8 一个汉字 3 字节，要按**码位**查，不能按字节查。
 */
#include <stdio.h>
#include <stdint.h>
#include "res/font_cjk16.h"

static const cjk_glyph_t *find(uint32_t cp)
{
    int lo = 0, hi = FONT_CJK16_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (font_cjk16[mid].cp == cp) return &font_cjk16[mid];
        if (font_cjk16[mid].cp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

/* 简易 UTF-8 解码：返回码位，p 前进 */
static uint32_t next_cp(const unsigned char **p)
{
    unsigned char c = **p;
    if (c < 0x80) { (*p)++; return c; }
    if ((c & 0xE0) == 0xC0) {
        uint32_t cp = ((c & 0x1F) << 6) | ((*p)[1] & 0x3F);
        *p += 2;
        return cp;
    }
    if ((c & 0xF0) == 0xE0) {
        uint32_t cp = ((c & 0x0F) << 12) | (((*p)[1]) & 0x3F) << 6 | ((*p)[2] & 0x3F);
        *p += 3;
        return cp;
    }
    (*p)++;
    return 0xFFFD;
}

int main(void)
{
    const char *words[] = {
        "你好世界", "今天天气不错", "农历节气", "木鱼功德", "闹钟倒计时",
        "微信扫一扫", "蓝牙已连接", "图片轮播间隔", "充电状态", "周末去爬山",
        0
    };
    int miss = 0, total = 0;
    for (int i = 0; words[i]; i++) {
        const unsigned char *p = (const unsigned char *)words[i];
        while (*p) {
            uint32_t cp = next_cp(&p);
            total++;
            if (!find(cp)) {
                printf("缺字: U+%04X\n", cp);
                miss++;
            }
        }
    }
    printf("字库 %d 字，抽查 %d 个字，缺失 %d 个\n", FONT_CJK16_COUNT, total, miss);
    return miss ? 1 : 0;
}
