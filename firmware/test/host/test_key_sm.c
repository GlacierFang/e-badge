/* 按键手势状态机 —— 主机侧单测（gcc 直接跑，CI 里也跑）
 *
 * 模拟真实轮询：每 10ms（以及稀疏 30ms）喂一次电平。
 * 覆盖：单击 / 双击 / 长按 / 抖动 / 抖动后单击 / 长按不补发单击 / 稀疏轮询不吞事件
 */
#include "../../src/ui/key_sm.h"
#include <stdio.h>

static int fails = 0;

typedef struct {
    uint32_t at;      /* 按下时刻 */
    uint32_t dur;     /* 按住毫秒 */
} press_t;

static int level_at(uint32_t t, const press_t *p, int n)
{
    for (int i = 0; i < n; i++) {
        if (t >= p[i].at && t < p[i].at + p[i].dur) return 0;
    }
    return 1;
}

/* 跑一遍，返回事件序列（最多 4 个） */
static int simulate(const press_t *p, int n, key_event_t *out, int max_out, int step_ms)
{
    key_sm_t sm;
    key_sm_init(&sm, 1);
    int count = 0;
    for (uint32_t t = 0; t <= 2000; t += (uint32_t)step_ms) {
        key_event_t ev = key_sm_feed(&sm, level_at(t, p, n), t);
        if (ev != KEY_EV_NONE && count < max_out) out[count++] = ev;
    }
    return count;
}

static void expect(const char *name, const press_t *p, int n,
                   int want_count, key_event_t want_first, int step_ms)
{
    key_event_t evs[4];
    int c = simulate(p, n, evs, 4, step_ms);
    int ok = (c == want_count) && (want_count == 0 || evs[0] == want_first);
    if (!ok) {
        printf("FAIL %-30s count=%d first=%d (want %d / %d)",
               name, c, c ? evs[0] : 0, want_count, want_first);
        puts("");
        fails++;
    } else {
        printf("ok   %-30s", name);
        puts("");
    }
}

int main(void)
{
    press_t single[]    = { {100, 60} };
    press_t dbl[]       = { {100, 60}, {200, 60} };
    press_t lng[]       = { {100, 700} };
    press_t bounce[]    = { {100, 5} };
    press_t bnc_click[] = { {100, 5}, {150, 60} };

    /* 正常轮询 10ms */
    expect("单击 -> 1 个 CLICK", single, 1, 1, KEY_EV_CLICK, 10);
    expect("双击 -> 1 个 DOUBLE", dbl, 2, 1, KEY_EV_DOUBLE, 10);
    expect("长按 -> 1 个 LONG", lng, 1, 1, KEY_EV_LONG, 10);
    expect("抖动 -> 无事件", bounce, 1, 0, KEY_EV_NONE, 10);
    expect("抖动后单击 -> 1 个 CLICK", bnc_click, 2, 1, KEY_EV_CLICK, 10);

    /* 稀疏轮询 30ms：事件不能被吞 */
    expect("稀疏轮询 单击不丢", single, 1, 1, KEY_EV_CLICK, 30);
    expect("稀疏轮询 长按不丢", lng, 1, 1, KEY_EV_LONG, 30);

    if (fails) {
        printf("%d failed", fails);
        puts("");
        return 1;
    }
    printf("all passed");
    puts("");
    return 0;
}
