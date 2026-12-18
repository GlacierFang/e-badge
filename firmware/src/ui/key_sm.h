/* 按键手势状态机（纯逻辑，不碰硬件 —— 便于主机侧单测）
 *
 * 消抖 20ms · 双击窗口 300ms · 长按阈值 600ms（规格书 §4）
 *
 * 时序约定：
 *  - 事件时刻一律以「消抖后」的边沿为基准（实际比手指动作晚 ~20ms）。
 *  - 双击窗口 = 第一次「松开」到第二次「按下」之间 < 300ms（+20ms 消抖容差）。
 *  - 长按在按住到 600ms 时立刻触发（不用等松手）。
 *  - 单击要等双击窗口过完且按键已松开才发（约 300ms 延迟）。
 */
#ifndef KEY_SM_H
#define KEY_SM_H

#include <stdint.h>

#define KEY_DEBOUNCE_MS 20
#define KEY_DOUBLE_MS   300
#define KEY_LONG_MS     600

typedef enum {
    KEY_EV_NONE = 0,
    KEY_EV_CLICK,
    KEY_EV_DOUBLE,
    KEY_EV_LONG,
} key_event_t;

typedef struct {
    int      raw;            /* 1=松开 0=按下 */
    int      stable;
    uint32_t raw_at;
    uint32_t press_at;
    uint32_t last_click_at;  /* 上一次单击的松开时刻（消抖后） */
    int      pending_single; /* 已单击、还在等第二下 */
    int      double_armed;   /* 第二下已按下，等松开确认双击 */
    int      long_fired;     /* 本次按住已经发过长按 */
    int      pressed;        /* 当前是否处于按住状态（不靠 press_at!=0 判断） */
} key_sm_t;

void key_sm_init(key_sm_t *sm, int level);
key_event_t key_sm_feed(key_sm_t *sm, int level, uint32_t now_ms);

#endif /* KEY_SM_H */
