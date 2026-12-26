/* 按键手势状态机 —— 主机侧单测（gcc 直接跑，CI 里也跑）
 *
 * 2026-12-26 新版语义：
 *   单击 = 松手立刻发（零延迟）；双击 = 第二下松手发（第二下按下距上次松手 ≤280ms）；
 *   长按 = 按住 600ms 当场发（松手不补发）。不再有「迟到双击」。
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

static void expect_seq(const char *name, const press_t *p, int n, int step_ms,
                       const key_event_t *want, int wn)
{
    key_event_t evs[8];
    int c = simulate(p, n, evs, 8, step_ms);
    int ok = (c == wn);
    for (int i = 0; ok && i < wn; i++) if (evs[i] != want[i]) ok = 0;
    if (!ok) {
        printf("FAIL %-36s got count=%d [", name, c);
        for (int i = 0; i < c; i++) printf("%d%s", evs[i], i + 1 < c ? "," : "");
        printf("]  want count=%d [", wn);
        for (int i = 0; i < wn; i++) printf("%d%s", want[i], i + 1 < wn ? "," : "");
        printf("]\n");
        fails++;
    } else {
        printf("ok   %-36s\n", name);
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
    { const key_event_t w[] = { KEY_EV_CLICK }; expect_seq("单击 -> CLICK", single, 1, 10, w, 1); }
    { const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_DOUBLE };
      expect_seq("双击 -> CLICK+DOUBLE（第一下已生效）", dbl, 2, 10, w, 2); }
    { const key_event_t w[] = { KEY_EV_LONG }; expect_seq("长按 -> LONG", lng, 1, 10, w, 1); }
    { const key_event_t w[] = { }; expect_seq("抖动 -> 无事件", bounce, 1, 10, w, 0); }
    { const key_event_t w[] = { KEY_EV_CLICK }; expect_seq("抖动后单击 -> CLICK", bnc_click, 2, 10, w, 1); }

    /* 稀疏轮询 30ms：事件不能被吞 */
    { const key_event_t w[] = { KEY_EV_CLICK }; expect_seq("稀疏轮询 单击不丢", single, 1, 30, w, 1); }
    { const key_event_t w[] = { KEY_EV_LONG }; expect_seq("稀疏轮询 长按不丢", lng, 1, 30, w, 1); }

    /* 第二下按住多久不影响双击判定（窗口看「按下」时刻） */
    { press_t slow_dbl[] = { {100, 60}, {200, 400} };
      const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_DOUBLE };
      expect_seq("第二下按住 400ms -> 仍是 DOUBLE", slow_dbl, 2, 10, w, 2); }

    /* 单击后第二下长按：第一下 CLICK 已发，第二下变 LONG，不补双击 */
    { press_t click_then_hold[] = { {100, 60}, {200, 700} };
      const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_LONG };
      expect_seq("单击后长按 -> CLICK+LONG", click_then_hold, 2, 10, w, 2); }

    /* 窗口边界：第二下按下距上次松手 270ms -> DOUBLE；300ms -> 两次单击 */
    { press_t dbl_250[] = { {100, 60}, {430, 60} };
      const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_DOUBLE };
      expect_seq("慢双击(间隔约250ms) -> DOUBLE", dbl_250, 2, 10, w, 2); }
    { press_t dbl_350[] = { {100, 60}, {530, 60} };
      const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_CLICK };
      expect_seq("间隔约350ms -> 两次 CLICK", dbl_350, 2, 10, w, 2); }
    { press_t just_out[] = { {100, 60}, {460, 60} };
      const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_CLICK };
      expect_seq("窗口外(约300ms) -> 两次 CLICK", just_out, 2, 10, w, 2); }

    /* 三击：CLICK + DOUBLE + CLICK（双击后窗口重置） */
    { press_t triple[] = { {100, 60}, {200, 60}, {400, 60} };
      const key_event_t w[] = { KEY_EV_CLICK, KEY_EV_DOUBLE, KEY_EV_CLICK };
      expect_seq("三击 -> CLICK+DOUBLE+CLICK", triple, 3, 10, w, 3); }

    /* 长按后紧接一次单击：不误判成双击 */
    { press_t long_then_click[] = { {100, 700}, {830, 60} };
      const key_event_t w[] = { KEY_EV_LONG, KEY_EV_CLICK };
      expect_seq("长按后单击 -> LONG+CLICK", long_then_click, 2, 10, w, 2); }

    /* 按住 440ms 的按住不算长按，算单击 */
    { press_t single_btn_hold[] = { {100, 440} };
      const key_event_t w[] = { KEY_EV_CLICK };
      expect_seq("按住 440ms -> 单击", single_btn_hold, 1, 10, w, 1); }

    /* 长按必须在按住到 600ms 时就发，不等松手 */
    {
        key_sm_t sm; key_sm_init(&sm, 1);
        uint32_t long_at = 0;
        for (uint32_t t = 0; t <= 900; t += 10) {
            int lvl = (t >= 100 && t < 900) ? 0 : 1;
            key_event_t ev = key_sm_feed(&sm, lvl, t);
            if (ev == KEY_EV_LONG && !long_at) long_at = t;
        }
        if (long_at == 0 || long_at > 760) { printf("FAIL 长按触发时刻=%u (want <=760)\n", long_at); fails++; }
        else printf("ok   长按在按住 600ms 左右触发 (t=%u)\n", long_at);
    }

    /* 单击零延迟：松手（去抖后）立刻发出，不等 280ms 窗口 */
    {
        key_sm_t sm; key_sm_init(&sm, 1);
        uint32_t click_at = 0;
        for (uint32_t t = 0; t <= 600; t += 10) {
            int lvl = (t >= 100 && t < 160) ? 0 : 1;   /* 按住 60ms，松手在 160 */
            key_event_t ev = key_sm_feed(&sm, lvl, t);
            if (ev == KEY_EV_CLICK && !click_at) click_at = t;
        }
        if (click_at == 0 || click_at > 230 || click_at < 160) {
            printf("FAIL 单击发出时刻=%u (want 160..230, 即松手+去抖)\n", click_at); fails++;
        } else {
            printf("ok   单击在松手后立刻发出 (t=%u)\n", click_at);
        }
    }

    if (fails) {
        printf("%d failed\n", fails);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
