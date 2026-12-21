/* 按键手势状态机（纯逻辑，不碰硬件 —— 便于主机侧单测）
 *
 * 消抖 20ms · 双击窗口 280ms · 长按阈值 600ms（规格书 §4）
 *
 * 时序约定：
 *  - 事件时刻一律以「消抖后」的边沿为基准（实际比手指动作晚 ~20ms）。
 *  - **双击窗口按两个口径任一成立**（2026-12-22 改）：
 *      (a) 第二次「按下」- 第一次「按下」 <= 280ms   ← 人的双击直觉
 *      (b) 第二次「按下」- 第一次「松开」 <= 280ms   ← 照顾按得慢的人
 *    只按 (b) 的话，第一次按住的时长会从窗口里被扣掉，按得慢一点就掉出窗口，
 *    双击时灵时不灵；两个口径取并集，两种手速都能命中。
 *  - **单击从「第一次按下」起算**：280ms 窗口过完且按键已松开才发
 *    （旧实现从「松开」起算 300ms -> 快速点按的体感延迟多出 20~80ms）。
 *  - 长按在按住到 600ms 时立刻触发（不用等松手）。
 *  - 单击要等双击窗口过完且按键已松开才发（约 280ms 延迟）。
 */
#ifndef KEY_SM_H
#define KEY_SM_H

#include <stdint.h>

#define KEY_DEBOUNCE_MS 20
#define KEY_DOUBLE_MS   280
#define KEY_LONG_MS     600
typedef enum {
    KEY_EV_NONE = 0,
    KEY_EV_CLICK,
    KEY_EV_DOUBLE,
    KEY_EV_LONG,
    /* 单击已经发出之后才来的第二下（按得慢的双击）。
     * 菜单里用它把「前进一格」撤销掉再退一格，保证双击永远回退一格；
     * 卡片里当普通单击处理（两次慢点 = 两次动作）。 */
    KEY_EV_LATE_DOUBLE,
} key_event_t;

typedef struct {
    int      raw;            /* 1=松开 0=按下 */
    int      stable;
    uint32_t raw_at;
    uint32_t press_at;
    uint32_t first_press_at; /* 本轮第一次按下的时刻（单击延迟从它起算） */
    uint32_t last_click_at;  /* 上一次单击的松开时刻（消抖后） */
    int      pending_single; /* 已单击、还在等第二下 */
    int      double_armed;   /* 第二下已按下，等松开确认双击 */
    int      long_fired;     /* 本次按住已经发过长按 */
    int      pressed;        /* 当前是否处于按住状态（不靠 press_at!=0 判断） */
    uint32_t click_at;       /* 上一次单击发出的时刻（迟到双击判定用） */
    int      late_double;    /* 本次按下是「迟到双击」的第二下 */
} key_sm_t;

void key_sm_init(key_sm_t *sm, int level);
key_event_t key_sm_feed(key_sm_t *sm, int level, uint32_t now_ms);

#endif /* KEY_SM_H */
