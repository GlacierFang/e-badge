/* 卡片框架 —— 11 张卡 + 功能选择菜单
 *
 * 每张卡一个模块，统一接口（见 08-交互与卡片菜单.md）：
 *   render  整屏绘制
 *   tick    定时推进（转盘、灯效、时钟、图库间隔、倒计时）
 *   click   单击（展示卡=回菜单；互动卡=核心动作）
 *   dbl     双击（卡内子项）
 *
 * 卡 ID 与 docs/08 §6 一致：0 图库 1 时钟 2 天气 3 二维码 4 木鱼
 *                          5 转盘 6 氛围灯 7 遥控器 8 通知歌词 9 倒计时 10 日历
 */
#ifndef CARDS_H
#define CARDS_H

#include <stdint.h>

#define CARD_COUNT 11
#define CARD_MENU  11          /* 菜单不是卡，是覆盖层 */

typedef struct {
    void (*render)(void);
    void (*tick)(uint32_t now_ms);
    void (*click)(void);
    void (*dbl)(void);
} card_t;

extern const card_t g_cards[CARD_COUNT];

/* 卡内共享状态（BLE / App 下发的数据落在这里） */
typedef struct {
    int   weather_code;        /* WMO 码 */
    int   temp_c;              /* 摄氏度 */
    int   is_day;
    int   moon_phase;          /* 0..100 */
    char  text[64];            /* 通知/歌词 */
    int   lamp_effect;         /* 0..5 */
    int   lamp_color;          /* RGB565（未取反） */
    int   lamp_brightness;     /* 0..100 */
    int   gallery_interval;    /* 图片切换间隔秒 */
    int   timer_total;         /* 倒计时总秒 */
    int   timer_left;          /* 倒计时剩余秒 */
    int   timer_running;
    int   merit;               /* 木鱼功德 */
    char  city[32];
    int   hid_key;         /* 遥控器当前选中的键 0..4 */
} app_state_t;

extern app_state_t g_state;

void cards_init(void);
void cards_set_wheel_json(const char *json);
void cards_tick(uint32_t now_ms);
void cards_render(int card_id);

/* 菜单（覆盖层）：当前选中项由 ui 层维护 */
#define CARD_MAX 16
/* 启用掩码 -> 卡片 id 列表（App 的循环池）；返回数量 */
int  cards_enabled(int *ids, int max);
/* 让图库缓存失效（覆盖层画过 / 调亮暗变化后调用） */
void cards_invalidate(void);
/* ids: 启用卡片的 id 列表（来自 cards_enabled）；sel 是 ids 里的下标 */
void menu_render(const int *ids, int count, int sel);
void menu_open(void);
void menu_close(void);
int  menu_is_open(void);

#endif /* CARDS_H */
