#include "key_sm.h"

/* 语义：**全程用电平**（1=松开 0=按下）。
 * raw / stable 存的都是电平；"按下"由 stable==0 表示。
 * （早前版本把 raw 存成 pressed、初值又用 level，语义混了，时间线整个错位。） */

static key_event_t on_transition(key_sm_t *sm, uint32_t now_ms)
{
    if (sm->stable == 0) {
        /* 刚刚按下 */
        sm->press_at = now_ms;
        return KEY_EV_NONE;
    }
    /* 刚刚松开 */
    uint32_t dur = now_ms - sm->press_at;
    if (dur >= KEY_LONG_MS) {
        sm->pending_single = 0;
        return KEY_EV_LONG;
    }
    if (sm->last_click_at && now_ms - sm->last_click_at < KEY_DOUBLE_MS) {
        sm->last_click_at = 0;
        sm->pending_single = 0;
        return KEY_EV_DOUBLE;
    }
    sm->last_click_at = now_ms;
    sm->pending_single = 1;
    return KEY_EV_NONE;
}

void key_sm_init(key_sm_t *sm, int level)
{
    sm->raw = level;
    sm->stable = level;
    sm->raw_at = 0;
    sm->press_at = 0;
    sm->last_click_at = 0;
    sm->pending_single = 0;
}

key_event_t key_sm_feed(key_sm_t *sm, int level, uint32_t now_ms)
{
    /* 1) 先把「已经保持够久的那次跳变」提交掉。
     *    顺序重要：轮询稀疏时，按下->抬起可能发生在两次轮询之间，
     *    不先提交就会把这次按下吞掉。 */
    if (sm->raw != sm->stable && now_ms - sm->raw_at >= KEY_DEBOUNCE_MS) {
        sm->stable = sm->raw;
        key_event_t ev = on_transition(sm, now_ms);
        if (ev != KEY_EV_NONE) return ev;
    }

    /* 2) 新的边沿 */
    if (level != sm->raw) {
        sm->raw = level;
        sm->raw_at = now_ms;
    }

    /* 3) 单击要等双击窗口过了才发（否则会被后来的第二下吃掉） */
    if (sm->pending_single && now_ms - sm->last_click_at >= KEY_DOUBLE_MS) {
        sm->pending_single = 0;
        return KEY_EV_CLICK;
    }
    return KEY_EV_NONE;
}
