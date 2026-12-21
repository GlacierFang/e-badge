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
#include "store/photo_store.h"
#include "store/photo_task.h"
#include "app/fw_version.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdlib.h>
#include <time.h>

static const char *TAG = "ebadge";

static int s_card = 0;             /* 当前卡 */
static int s_menu_sel = 0;          /* 菜单选中项 */
static int s_menu_click_from = 0;    /* 上一次单击（前进一格）之前的选中项 */
static uint32_t s_menu_click_at = 0; /* 上一次单击的时刻 */
static int s_screen_off = 0;        /* 熄屏 */
static uint32_t s_last_input = 0;
static uint32_t s_last_render = 0;
static int s_linked_prev = 0;
static int s_ever_linked = 0;    /* 本次开机是否连过手机 */

static void enter_menu(void)
{
    menu_open();
    s_menu_sel = s_card;
    s_menu_click_at = 0;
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

void app_main(void)
{
    /* NVS 必须最先初始化：PHY 校准数据、NimBLE 存储、设备配置都在里面 */
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    } else {
        ESP_ERROR_CHECK(nvs_err);
    }

    /* 时区必须开机就设：App 推的是 unix 时间，本地显示要按 CST-8 换算（否则差 8 小时） */
    setenv("TZ", "CST-8", 1);
    tzset();

    ESP_LOGI(TAG, "电子吧唧 E-Badge 启动, 固件版本 %s", FW_VERSION);
    gfx_init();
    lcd_init();
    cards_init();
    app_init();
    input_init();
    ble_init();
    photo_store_init();
    photo_task_start();     /* 图片存储任务：FAT 读写都在它那儿做，不堵 BLE */
    /* 没有照片时默认落时钟卡（不落在空图库那张占位页上） */
    if (photo_count() <= 0) { s_card = 1; ble_set_current_card(s_card); }

    /* 冷启动开机动画（约 3 秒，任意按键可跳过） */
    boot_anim_run();

    s_last_input = (uint32_t)(esp_timer_get_time() / 1000);

    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);

        /* ---- 是否连着手机 ----
         * 规则：
         *   · 开机后**还没连过**手机 -> 整屏「等待手机蓝牙连接」，按键全部屏蔽
         *     （这时候还没对时、没数据，也没必要让用户操作）
         *   · **连过一次之后**再断开 -> 照常进卡片界面、按键照常可用，
         *     屏幕不做任何「未连接」标记 —— 设备本来就是个能独立用的电子吧唧，
         *     App 只是配置端，关掉 App 不该让它变砖。 */
        int linked = ble_connected();
        if (linked != s_linked_prev) {
            /* 连接状态变了：复位界面状态。
             * 断线前开着菜单 -> 收线；熄屏状态下连上 -> 唤醒（否则连上了还是黑屏）。 */
            s_linked_prev = linked;
            if (linked) s_ever_linked = 1;
            menu_close();
            if (linked && s_screen_off) {
                lcd_wake();
                s_screen_off = 0;
                gfx_set_dim(0);
            }
            cards_invalidate();
            ESP_LOGI(TAG, "手机连接：%s", linked ? "已连接" : "已断开");
        }
        /* 能不能操作/显示卡片：连着，或者连过一次（之后断开了照样能用） */
        int usable = linked || s_ever_linked;

        /* ---- 按键 ---- */
        input_event_t ev = input_poll();
        if (ev != EV_NONE && usable) {
            s_last_input = now;
            if (s_screen_off) {
                lcd_wake();
                s_screen_off = 0;
                gfx_set_dim(0);
                cards_invalidate();
                continue;
            }
            /* 「迟到双击」（双击按得慢，单击已经先发出去了）：
             * 菜单里 = 双击（回退一格）；卡片里 = 普通单击（两次慢点 = 两次动作）。 */
            if (ev == EV_LATE_DOUBLE && !menu_is_open()) ev = EV_CLICK;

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
                        s_menu_click_from = s_menu_sel;
                        s_menu_sel = (s_menu_sel + 1) % CARD_COUNT;
                        s_menu_click_at = now;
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
                case EV_LATE_DOUBLE:
                    /* 菜单里：把刚才那次「前进一格」撤销掉，再退一格 ->
                     * 净效果仍然是回到上一个选项（双击永远只退一格，
                     * 绝不会出现「双击按得慢 -> 反而前进了两格」）。 */
                    if (menu_is_open()) {
                        if (s_menu_click_at && (now - s_menu_click_at) <= 700) {
                            s_menu_sel = (s_menu_click_from + CARD_COUNT - 1) % CARD_COUNT;
                        } else {
                            s_menu_sel = (s_menu_sel + CARD_COUNT - 1) % CARD_COUNT;
                        }
                        s_menu_click_at = 0;
                    } else {
                        if (g_cards[s_card].click) {
                            g_cards[s_card].click();
                        } else {
                            enter_menu();
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        /* ---- 空闲降亮 ----
         * 单位：now / s_last_input 是**毫秒**，app_idle_sec() 是**秒**。
         * 之前直接比 (now - s_last_input) > idle，等于把 60 秒阈值当成 60 毫秒：
         * 开机 60ms 就进暗色板（文字全暗 = 「颜色渲染不对」），每次按键后又反复进出。 */
        int idle = app_idle_sec();
        int want_dim = (!s_screen_off && idle > 0 &&
                        (now - s_last_input) > (uint32_t)idle * 1000) ? 1 : 0;
        if (want_dim != gfx_dim()) {
            gfx_set_dim(want_dim);
            cards_invalidate();
            if (want_dim) ESP_LOGI(TAG, "空闲 -> 降亮待机");
        }

        /* ---- 定时推进 ---- */
        if (!menu_is_open()) cards_tick(now);   /* 菜单打开时冻结卡片动画（防止菜单下面还在动） */
        ble_tick(now);

        /* ---- 渲染（10fps，省电） ---- */
        if (now - s_last_render >= 100) {
            s_last_render = now;
            if (!s_screen_off) {
                if (!usable) {
                    cards_render_waiting();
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
