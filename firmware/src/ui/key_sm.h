/* 按键手势状态机（纯逻辑，不碰硬件 —— 便于主机侧单测）
 *
 * 消抖 20ms · 双击窗口 300ms · 长按阈值 600ms（规格书 §4）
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
    uint32_t last_click_at;
    int      pending_single;
} key_sm_t;

void key_sm_init(key_sm_t *sm, int level);
key_event_t key_sm_feed(key_sm_t *sm, int level, uint32_t now_ms);

#endif /* KEY_SM_H */
