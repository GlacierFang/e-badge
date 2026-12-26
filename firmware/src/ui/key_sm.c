#include "key_sm.h"

/* 语义：**全程用电平**（1=松开 0=按下）。
 * raw / stable 存的都是电平；"按下"由 stable==0 表示。 */

void key_sm_init(key_sm_t *sm, int level)
{
    sm->raw = level;
    sm->stable = level;
    sm->raw_at = 0;
    sm->press_at = 0;
    sm->last_click_at = 0;
    sm->long_fired = 0;
    sm->pressed = 0;
    sm->armed_double = 0;
}

key_event_t key_sm_feed(key_sm_t *sm, int level, uint32_t now_ms)
{
    /* 1) 先把「已经保持够久的那次跳变」提交掉 */
    if (sm->raw != sm->stable && now_ms - sm->raw_at >= KEY_DEBOUNCE_MS) {
        sm->stable = sm->raw;
        if (sm->stable == 0) {
            /* 按下（消抖后） */
            sm->press_at = now_ms;
            sm->long_fired = 0;
            sm->pressed = 1;
            /* 第二下「按下」距上一次单击「松手」≤ 窗口 -> 这一下按双击算 */
            sm->armed_double = (sm->last_click_at &&
                                (now_ms - sm->last_click_at) <= (uint32_t)KEY_DOUBLE_MS) ? 1 : 0;
        } else {
            /* 松开（消抖后）—— 手势就在这一刻判定，不再等窗口 */
            uint32_t dur = now_ms - sm->press_at;
            int was_long = sm->long_fired;
            int was_dbl = sm->armed_double;
            sm->long_fired = 0;
            sm->armed_double = 0;
            sm->pressed = 0;
            if (was_long) return KEY_EV_NONE;      /* 长按已在按住期间发过 */
            if (dur >= KEY_LONG_MS) {               /* 稀疏轮询兜底 */
                sm->last_click_at = 0;
                return KEY_EV_LONG;
            }
            if (was_dbl) {
                sm->last_click_at = 0;              /* 双击后重置：第三下重新算单击 */
                return KEY_EV_DOUBLE;
            }
            sm->last_click_at = now_ms;
            return KEY_EV_CLICK;
        }
    }

    /* 2) 新的边沿 */
    if (level != sm->raw) {
        sm->raw = level;
        sm->raw_at = now_ms;
    }

    /* 3) 长按：按住到 600ms 当场触发，不等松手 */
    if (sm->stable == 0 && sm->pressed && !sm->long_fired &&
        now_ms - sm->press_at >= KEY_LONG_MS) {
        sm->long_fired = 1;
        sm->armed_double = 0;      /* 长按这下的松手不算双击 */
        sm->last_click_at = 0;     /* 长按之后，下一次单击不接上双击窗口 */
        return KEY_EV_LONG;
    }
    return KEY_EV_NONE;
}
