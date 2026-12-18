/* 电子吧唧 E-Badge —— 主程序
 *
 * 交互（docs/08）：
 *   主界面：单击=开菜单(或互动卡动作) · 双击=卡内子项 · 长按=熄屏/唤醒
 *   菜单  ：单击=下一项 · 双击=上一项 · 长按=确认进入
 *   互动卡：单击=核心动作 · 双击=回菜单
 *
 * 空闲降亮：无操作超过 app_idle_sec() -> 切暗色板（类似息屏待机）
 * 蓝牙未配对时：屏幕上显示 6 位配对码，用户在 App 里输入
 */
#include "app/app.h"
#include "ble/ble.h"
#include "ble/hid.h"
#include "ble/proto.h"
#include "cards/cards.h"
#include "gfx/gfx.h"
#include "hal/board.h"
#include "hal/gc9a01.h"
#include "ui/input.h"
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
static int s_menu_sel = 0;          /* 菜单选中项（s_ids 里的下标） */
static int s_ids[CARD_MAX];        /* 启用卡片 id 列表（App 的循环池） */
static int s_idn = 0;
static int s_screen_off = 0;        /* 熄屏 */
static int s_overlay_last = 0;
static uint32_t s_last_input = 0;
static uint32_t s_last_render = 0;

static int card_pos(int card)
{
    for (int i = 0; i < s_idn; i++) {
        if (s_ids[i] == card) return i;
    }
    return 0;
}

static void enter_menu(void)
{
    menu_open();
    s_idn = cards_enabled(s_ids, CARD_MAX);
    s_menu_sel = card_pos(s_card);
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

/* 未配对时显示配对码 */
static void draw_pairing(void)
{
    gfx_fill_rect(0, 60, GFX_W, 120, gfx_color(0x0A, 0x0C, 0x11));
    gfx_text_cjk_center(76, "配对码", gfx_pal_muted());
    gfx_text_ascii_center(104, ble_pin(), &font_16x32, gfx_pal_accent());
    gfx_text_cjk_center(150, "在 App 中输入", gfx_pal_muted());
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

    s_idn = cards_enabled(s_ids, CARD_MAX);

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

            if (s_idn <= 0) s_idn = cards_enabled(s_ids, CARD_MAX);

            switch (ev) {
                case EV_LONG:
                    if (menu_is_open()) {
                        exit_menu(s_ids[s_menu_sel]);   /* 菜单里长按 = 确认进入 */
                    } else {
                        lcd_sleep();
                        s_screen_off = 1;
                    }
                    break;
                case EV_CLICK:
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + 1) % s_idn;
                    } else if (g_cards[s_card].click) {
                        g_cards[s_card].click();
                    } else {
                        enter_menu();
                    }
                    break;
                case EV_DOUBLE:
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + s_idn - 1) % s_idn;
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
        if (!s_screen_off && idle > 0 && (now - s_last_input) > (uint32_t)idle) {
            if (!gfx_dim()) {
                gfx_set_dim(1);
                cards_invalidate();
                ESP_LOGI(TAG, "空闲 -> 降亮待机");
            }
        } else if (gfx_dim()) {
            gfx_set_dim(0);
            cards_invalidate();
        }

        /* ---- 定时推进 ---- */
        cards_tick(now);
        hid_tick(now);
        ble_tick(now);
        wifi_tick(now);

        /* ---- 渲染（10fps，省电） ---- */
        if (now - s_last_render >= 100) {
            s_last_render = now;
            if (!s_screen_off) {
                int overlay = menu_is_open() || (ble_connected() && !ble_authed());
                if (overlay != s_overlay_last) {
                    cards_invalidate();
                    s_overlay_last = overlay;
                }
                cards_render(s_card);
                if (menu_is_open()) menu_render(s_ids, s_idn, s_menu_sel);
                if (ble_connected() && !ble_authed()) draw_pairing();
                gfx_flush();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
