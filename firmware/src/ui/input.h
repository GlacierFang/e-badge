/* 单微动按键状态机（GPIO5，内部上拉，低电平触发）
 *
 * 手势（见 docs/08-交互与卡片菜单.md §2）：
 *   消抖 20ms · 双击窗口 300ms · 长按阈值 600ms
 */
#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

typedef enum {
    EV_NONE = 0,
    EV_CLICK,
    EV_DOUBLE,
    EV_LONG,
    /* 单击已经发出之后的「迟到双击」：菜单里 = 回退一格；卡片里 = 普通单击 */
    EV_LATE_DOUBLE,
} input_event_t;

void input_init(void);
/* 轮询；返回本次产生的事件 */
input_event_t input_poll(void);

#endif /* INPUT_H */
