/* 电子吧唧 E-Badge —— 主程序
 *
 * 交互（docs/08）：
 *   主界面：单击=开菜单 · 双击=卡内子项 · 长按=熄屏/唤醒
 *   菜单  ：单击=下一项 · 双击=上一项 · 长按=确认进入
 *   互动卡：单击=核心动作 · 双击=回菜单
 *
 * 空闲降亮：无操作超过 idle_sec -> 切暗色板（类似息屏待机）
 */
#include "cards/cards.h"
#include "gfx/gfx.h"
#include "hal/board.h"
#include "hal/gc9a01.h"
#include "ui/input.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ebadge";

#define IDLE_SEC_DEFAULT 60
#define IDLE_SEC_MAX     600

static int s_card = 0;             /* 当前卡 */
static int s_menu_sel = 0;          /* 菜单选中项 */
static int s_screen_off = 0;        /* 熄屏 */
static uint32_t s_last_input = 0;
static uint32_t s_last_render = 0;
static int s_idle_sec = IDLE_SEC_DEFAULT;

static void enter_menu(void)
{
    menu_open();
    s_menu_sel = s_card;
}

static void exit_menu(int to_card)
{
    menu_close();
    s_card = to_card;
}

void app_main(void)
{
    ESP_LOGI(TAG, "电子吧唧 E-Badge 启动");
    gfx_init();
    lcd_init();
    cards_init();
    input_init();

    s_last_input = esp_timer_get_time() / 1000;

    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);

        /* ---- 按键 ---- */
        input_event_t ev = input_poll();
        if (ev != EV_NONE) {
            s_last_input = now;
            if (s_screen_off) {
                /* 熄屏时任意键先唤醒 */
                lcd_wake();
                s_screen_off = 0;
                gfx_set_dim(0);
                continue;
            }
            switch (ev) {
                case EV_LONG:
                    if (menu_is_open()) {
                        /* 菜单里长按 = 确认进入当前项 */
                        exit_menu(s_menu_sel);
                    } else {
                        lcd_sleep();
                        s_screen_off = 1;
                    }
                    break;
                case EV_CLICK:
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + 1) % CARD_COUNT;
                    } else {
                        enter_menu();
                    }
                    break;
                case EV_DOUBLE:
                    if (menu_is_open()) {
                        s_menu_sel = (s_menu_sel + CARD_COUNT - 1) % CARD_COUNT;
                    } else if (g_cards[s_card].dbl) {
                        g_cards[s_card].dbl();
                    }
                    break;
                default:
                    break;
            }
        }

        /* ---- 空闲降亮 ---- */
        if (!s_screen_off && s_idle_sec > 0 && (now - s_last_input) > (uint32_t)s_idle_sec) {
            if (!gfx_dim()) {
                gfx_set_dim(1);
                ESP_LOGI(TAG, "空闲 -> 降亮待机");
            }
        } else if (gfx_dim()) {
            gfx_set_dim(0);
        }

        /* ---- 定时推进 ---- */
        cards_tick(now);

        /* ---- 渲染（10fps 足够，省电） ---- */
        if (now - s_last_render >= 100) {
            s_last_render = now;
            if (!s_screen_off) {
                cards_render(s_card);
                if (menu_is_open()) menu_render(s_menu_sel, CARD_COUNT);
                gfx_flush();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
