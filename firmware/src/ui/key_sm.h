/* 按键手势状态机（纯逻辑，不碰硬件 —— 便于主机侧单测）
 *
 * 消抖 20ms · 双击窗口 280ms · 长按阈值 600ms（docs/08 §2）
 *
 * 2026-12-26 定稿（解决「单击和双击混淆」）：
 *  - **单击：松手立刻发**，绝不等第二下（原来要等 280ms 窗口过完，手感像丢键）。
 *  - **双击：第二下松手时发**；条件 = 第二下「按下」距上一次单击「松手」≤ 280ms。
 *    双击只是倒计时卡「撤上一下 + 退出回菜单」的快捷手势；菜单里双击当两次单击
 *    （前进两格），其他卡当普通单击。不再有「迟到双击 / 回退一格」那套补丁。
 *  - **长按：按住到 600ms 立刻发**（不等松手）；松手不再补发单击/双击。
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
} key_event_t;

typedef struct {
    int      raw;            /* 1=松开 0=按下 */
    int      stable;
    uint32_t raw_at;
    uint32_t press_at;
    uint32_t last_click_at;  /* 上一次「单击」的松开时刻（判双击窗口用） */
    int      long_fired;     /* 本次按住已经发过长按 */
    int      pressed;        /* 当前是否处于按住状态 */
    int      armed_double;   /* 本次按下落在双击窗口里 -> 松手报 DOUBLE */
} key_sm_t;

void key_sm_init(key_sm_t *sm, int level);
key_event_t key_sm_feed(key_sm_t *sm, int level, uint32_t now_ms);

#endif /* KEY_SM_H */
