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
static int s_overlay_last = 0;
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

/* 未配对时显示配对码 */
static void draw_pairing(void)
{
    gfx_fill_rect(0, 60, GFX_W, 120, gfx_color(0x0A, 0x0C, 0x11));
    gfx_text_cjk_center(76, "蓝牙配对码", gfx_pal_muted());
    gfx_text_ascii_center(104, ble_pin(), &font_16x32, gfx_pal_accent());
    if (ble_pair_numcmp()) {
        gfx_text_cjk_center(150, "核对手机上的数字一致", gfx_pal_muted());
    } else {
        gfx_text_cjk_center(150, "在手机蓝牙里输入", gfx_pal_muted());
    }
    /* 调试行：ev=最近 GAP 事件号（-1 表示一个都没收到），xN=开机以来事件数。
     * 手机点配对后看这里：x 还是 0 -> 手机根本没发连接请求；变成 0/1 之类的 -> 手机连上了。 */
    {
        char dbg[24];
        snprintf(dbg, sizeof(dbg), "ev%d s%d x%d r%d", ble_dbg_last_ev(), ble_dbg_ev_stat(), ble_dbg_ev_count(), ble_dbg_sec_rc());
        gfx_text_ascii_center(176, dbg, &font_8x16, gfx_pal_muted());
    }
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
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + 1) % CARD_COUNT;
                    } else if (g_cards[s_card].click) {
                        g_cards[s_card].click();
                    } else {
                        enter_menu();
                    }
                    break;
                case EV_DOUBLE:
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
                int overlay = menu_is_open() || ble_show_pairing();
                if (overlay != s_overlay_last) {
                    cards_invalidate();
                    s_overlay_last = overlay;
                }
                cards_render(s_card);
                if (menu_is_open()) menu_render(s_menu_sel, CARD_COUNT);
                if (ble_show_pairing()) draw_pairing();
                gfx_flush();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
