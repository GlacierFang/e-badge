#include "key_sm.h"

/* 语义：**全程用电平**（1=松开 0=按下）。
 * raw / stable 存的都是电平；"按下"由 stable==0 表示。 */

void key_sm_init(key_sm_t *sm, int level)
{
    sm->raw = level;
    sm->stable = level;
    sm->raw_at = 0;
    sm->press_at = 0;
    sm->first_press_at = 0;
    sm->last_click_at = 0;
    sm->pending_single = 0;
    sm->double_armed = 0;
    sm->long_fired = 0;
    sm->pressed = 0;
    sm->click_at = 0;
    sm->late_double = 0;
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
            sm->late_double = 0;
            /* 双击判定：两个口径任一成立就算
             *   (a) 第二次按下 - 第一次按下 <= 280ms（人的双击直觉）
             *   (b) 第二次按下 - 第一次松开 <= 280ms（照顾按得慢的人）
             * 单击还没发出去，所以双击永远不会被单击抢走 —— 这是"回退 O(1)"的前提。 */
            int in_window = ((now_ms - sm->first_press_at) <= (uint32_t)KEY_DOUBLE_MS ||
                              (now_ms - sm->last_click_at) <= (uint32_t)KEY_DOUBLE_MS);
            if (!sm->late_double && sm->pending_single && in_window) {
                sm->pending_single = 0;
                sm->double_armed = 1;
            } else if (!sm->pending_single && sm->click_at && in_window) {
                /* 迟到双击：单击已经先发出去了（pending_single 已清），
                 * 但这一下还在「松开后 280ms」窗口里 —— 多半是用户双击按得慢。
                 * 菜单层会用它撤销那一步前进、再退一格，净效果仍然回退一格。 */
                sm->late_double = 1;
                sm->first_press_at = now_ms;
            } else {
                sm->first_press_at = now_ms;   /* 新的一轮 */
            }
        } else {
            /* 松开（消抖后） */
            uint32_t dur = now_ms - sm->press_at;
            int was_double = sm->double_armed;
            int was_long = sm->long_fired;
            int was_late = sm->late_double;
            sm->double_armed = 0;
            sm->long_fired = 0;
            sm->late_double = 0;
            sm->pressed = 0;
            if (was_long) return KEY_EV_NONE;      /* 长按已在按住期间发过 */
            if (dur >= KEY_LONG_MS) {
                /* 稀疏轮询兜底：这次按住 >=600ms 但没赶上按住期间的检查 */
                sm->pending_single = 0;
                return KEY_EV_LONG;
            }
            if (was_double) return KEY_EV_DOUBLE;
            if (was_late) return KEY_EV_LATE_DOUBLE;
            sm->last_click_at = now_ms;
            sm->pending_single = 1;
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
        sm->pending_single = 0;
        sm->double_armed = 0;
        return KEY_EV_LONG;
    }

    /* 4) 单击：从**第一次按下**起算，双击窗口过完 + 按键已松开才发
     *    （raw 也必须是松开，避免按住期间误发） */
    if (sm->stable == 1 && sm->raw == 1 && sm->pending_single &&
        now_ms - sm->first_press_at >= (uint32_t)KEY_DOUBLE_MS) {
        sm->pending_single = 0;
        sm->click_at = now_ms;
        return KEY_EV_CLICK;
    }
    return KEY_EV_NONE;
}
