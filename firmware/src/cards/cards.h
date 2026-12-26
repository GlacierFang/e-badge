/* 卡片框架 —— 8 张卡 + 功能选择菜单
 *
 * 每张卡一个模块，统一接口（见 08-交互与卡片菜单.md）：
 *   render  整屏绘制
 *   tick    定时推进（转盘、灯效、时钟、图库间隔、倒计时）
 *   click   单击（无动作的卡=打开菜单；互动卡=核心动作；松手立刻执行）
 *   dbl     双击（2026-12-26 只给倒计时卡：撤销上一下 + 主循环随后回菜单）
 *
 * 卡 ID 与 docs/08 §6 一致：0 图库 1 时钟 2 天气月相 3 木鱼
 *                          4 氛围灯 5 倒计时 6 日历 7 重置设备
 * （原「遥控器卡 / BLE HID / 通知歌词 / 转盘 / 二维码」已砍掉）
 */
#ifndef CARDS_H
#define CARDS_H

#include <stdint.h>

#define CARD_COUNT 8
#define CARD_MENU  8          /* 菜单不是卡，是覆盖层 */

typedef struct {
    void (*render)(void);
    void (*tick)(uint32_t now_ms);
    void (*click)(void);
    void (*dbl)(void);
    void (*longp)(void);   /* 卡片级长按（目前只有倒计时卡：换档位；其他卡长按=回菜单） */
} card_t;

extern const card_t g_cards[CARD_COUNT];

/* 卡内共享状态（BLE / App 下发的数据落在这里） */
typedef struct {
    int   weather_code;        /* WMO 码 */
    int   temp_c;              /* 摄氏度 */
    int   weather_valid;       /* 是否真的收到过 App 的天气（没收到就不显示假数据） */
    int   is_day;
    int   moon_phase;          /* 0..100 */
    int   lamp_effect;         /* 0..5 */
    int   lamp_color;          /* 24 位 RGB（0xRRGGBB），由 App 下发；设备端不取反 */
    int   lamp_brightness;     /* 0..100 */
    int   gallery_interval;    /* 图片切换间隔秒 */
    int   timer_total;         /* 倒计时总秒 */
    int   timer_left;          /* 倒计时剩余秒 */
    int   timer_running;
    int   merit;               /* 木鱼功德 */
    char  city[32];
} app_state_t;

extern app_state_t g_state;

void cards_init(void);
void cards_tick(uint32_t now_ms);
void cards_render(int card_id);
/* 未连接手机时的整屏页（不是卡片）：蓝牙图标 + 「等待手机蓝牙连接」 */
void cards_render_waiting(void);

/* 菜单（覆盖层）：当前选中项由 ui 层维护 */
/* 让图库缓存失效（覆盖层画过 / 调亮暗变化后调用） */
void cards_invalidate(void);
void menu_render(int sel, int count);
void menu_open(void);
void menu_close(void);
int  menu_is_open(void);

#endif /* CARDS_H */
