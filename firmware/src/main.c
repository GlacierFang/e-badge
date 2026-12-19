/* 电子吧唧 E-Badge —— 主程序
 *
 * 交互（docs/08）：
 *   主界面：单击=开菜单(或互动卡动作) · 双击=卡内子项 · 长按=熄屏/唤醒
 *   菜单  ：单击=下一项 · 双击=上一项 · 长按=确认进入
 *   互动卡：单击=核心动作 · 双击=回菜单
 *
 * 空闲降亮：无操作超过 app_idle_sec() -> 切暗色板（类似息屏待机）
 * 蓝牙配对：Just Works（无配对码），系统/App 发起绑定即可
 */
#include "app/app.h"
#include "ble/ble.h"
#include "ble/proto.h"
#include "cards/cards.h"
#include "gfx/gfx.h"
#include "hal/board.h"
#include "hal/gc9a01.h"
#include "ui/input.h"
#include "ui/boot_anim.h"
#include "wifi/wifi.h"
#include "store/photo_store.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdlib.h>
#include <time.h>

static const char *TAG = "ebadge";

static int s_card = 0;             /* 当前卡 */
static int s_menu_sel = 0;          /* 菜单选中项 */
static int s_screen_off = 0;        /* 熄屏 */
static uint32_t s_last_input = 0;
static uint32_t s_last_render = 0;

static void enter_menu(void)
{
    menu_open();
    s_menu_sel = s_card;
}

static void exit_menu(int to_card)
{
    menu_close();
    s_card = to_card;
    ble_set_current_card(to_card);
}

/* app.c 通过它切卡 */
void ui_set_card(int card_id)
{
    exit_menu(card_id);
    ble_send_state();
    ESP_LOGI(TAG, "切到卡 %d", card_id);
}

/* 未配对：整屏「等待蓝牙配对」页（不允许进菜单） */
static void draw_wait_pairing(void)
{
    gfx_draw_res("ui_bluetooth", 96, 62, 2);      /* 24x24 -> 48x48 */
    gfx_text_cjk_center(130, "等待蓝牙配对", gfx_pal_fg());
    gfx_text_cjk_center(160, "打开小徽章 App", gfx_pal_muted());
    gfx_text_cjk_center(184, "搜索设备连接", gfx_pal_muted());
}

void app_main(void)
{
    /* 时区必须开机就设：蓝牙对时路径不经过 wifi（否则 localtime 是 UTC，差 8 小时） */
    setenv("TZ", "CST-8", 1);
    tzset();

    ESP_LOGI(TAG, "电子吧唧 E-Badge 启动");
    gfx_init();
    lcd_init();
    cards_init();
    app_init();
    input_init();
    ble_init();
    wifi_init();
    photo_store_init();
    /* 没有照片时默认落时钟卡（不落在空图库那张占位页上） */
    if (photo_count() <= 0) { s_card = 1; ble_set_current_card(s_card); }

    /* 冷启动开机动画（约 3 秒，任意按键可跳过） */
    boot_anim_run();

    s_last_input = (uint32_t)(esp_timer_get_time() / 1000);

    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);

        /* ---- 按键 ---- */
        input_event_t ev = input_poll();
        if (ev != EV_NONE) {
            s_last_input = now;
            if (s_screen_off) {
                lcd_wake();
                s_screen_off = 0;
                gfx_set_dim(0);
                cards_invalidate();
                continue;
            }
            /* 按键事件上报给 App */
            uint8_t e = (ev == EV_CLICK) ? 1 : (ev == EV_DOUBLE ? 2 : 3);
            ble_send(PKG_BUTTON, &e, 1);

            switch (ev) {
                case EV_LONG:
                    if (!ble_is_paired()) { lcd_sleep(); s_screen_off = 1; break; }   /* 未配对只允许熄屏/唤醒 */
                    if (menu_is_open()) {
                        exit_menu(s_menu_sel);   /* 菜单里长按 = 确认进入 */
                    } else if (g_cards[s_card].longp) {
                        g_cards[s_card].longp();   /* 卡片自带长按动作（倒计时：换档位） */
                    } else {
                        lcd_sleep();
                        s_screen_off = 1;
                    }
                    break;
                case EV_CLICK:
                    if (!ble_is_paired()) break;      /* 未配对：不允许进菜单 */
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + 1) % CARD_COUNT;
                    } else if (g_cards[s_card].click) {
                        g_cards[s_card].click();
                    } else {
                        enter_menu();
                    }
                    break;
                case EV_DOUBLE:
                    if (!ble_is_paired()) break;
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + CARD_COUNT - 1) % CARD_COUNT;
                    } else if (g_cards[s_card].dbl) {
                        g_cards[s_card].dbl();
                    } else {
                        enter_menu();
                    }
                    break;
                default:
                    break;
            }
        }

        /* ---- 空闲降亮 ---- */
        int idle = app_idle_sec();
        int want_dim = (!s_screen_off && idle > 0 && (now - s_last_input) > (uint32_t)idle) ? 1 : 0;
        if (want_dim != gfx_dim()) {
            gfx_set_dim(want_dim);
            cards_invalidate();
            if (want_dim) ESP_LOGI(TAG, "空闲 -> 降亮待机");
        }

        /* ---- 定时推进 ---- */
        if (!menu_is_open()) cards_tick(now);   /* 菜单打开时冻结卡片动画（防止菜单下面还在动） */
        ble_tick(now);
        wifi_tick(now);

        /* ---- 渲染（10fps，省电） ---- */
        if (now - s_last_render >= 100) {
            s_last_render = now;
            if (!s_screen_off) {
                if (!ble_is_paired()) {
                    gfx_clear(COL_BG);
                    draw_wait_pairing();
                } else if (menu_is_open()) {
                    menu_render(s_menu_sel, CARD_COUNT);   /* 菜单整屏覆盖，不再在下面画卡片 */
                } else {
                    cards_render(s_card);
                }
                gfx_flush();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
