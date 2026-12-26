/* 电子吧唧 E-Badge —— 主程序
 *
 * 交互（docs/08，2026-12-26 定稿）：
 *   菜单  ：单击=下一项（立刻）· 长按=进入当前项（没有双击，快速两下=两格）
 *   卡片  ：单击=卡片动作（无动作卡=打开菜单）· 长按=退出回菜单
 *           倒计时卡例外：长按=换档位；双击=撤上一下并退出回菜单
 *   没有长按熄屏了：空闲降亮/息屏时长都归 App 设（可设长亮）
 *
 * 空闲：无操作超过 app_sleep_sec() -> 息屏（0=长亮，App 设）；降亮能力已删（2026-12-26）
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
static int s_screen_off = 0;        /* 熄屏 */
static uint32_t s_last_input = 0;
static uint32_t s_last_render = 0;
static int s_linked_prev = 0;
static int s_ever_linked = 0;    /* 本次开机是否连过手机 */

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

/* App 主动操作到达时调用（PING / 切卡 / 灯效 / 传图 / 倒计时设定）：请求点亮屏幕。
 * 注意：这个函数是从 NimBLE 任务（GATT 写回调）调进来的，**不能直接碰 LCD/GFX**，
 * 只置标志 + 刷新空闲计时，真正点屏由主循环做。
 * 15 分钟一次的定时推送（对时/天气）不会调到这里，免得半夜自己亮起来。 */
static volatile int s_wake_req = 0;
void ui_wake_screen(void)
{
    s_last_input = (uint32_t)(esp_timer_get_time() / 1000);
    s_wake_req = 1;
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

        /* ---- App 请求唤醒（标志由 BLE 任务置，这里在主线程序里点屏） ---- */
        if (s_wake_req) {
            s_wake_req = 0;
            if (s_screen_off) {
                lcd_wake();
                s_screen_off = 0;
                gfx_set_dim(0);
                cards_invalidate();
                ESP_LOGI(TAG, "App -> 唤醒屏幕");
            }
        }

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
            /* 按键事件上报给 App */
            uint8_t e = (ev == EV_CLICK) ? 1 : (ev == EV_DOUBLE ? 2 : 3);
            ble_send(PKG_BUTTON, &e, 1);

            /* 手势语义（2026-12-26 定稿）：
             *   菜单   ：单击 = 下一项，长按 = 进入当前项（没有双击；快速两下 = 两格）
             *   卡片   ：单击 = 卡片动作（无动作卡 = 打开菜单）
             *           长按 = 退出回菜单（倒计时卡长按仍是换档位）
             *           双击 = 目前只有倒计时卡有：撤上一下 + 退出回菜单
             *   熄屏   ：没有手势了 —— 空闲时长由 App 设（可设长亮），见下面的空闲息屏 */
            switch (ev) {
                case EV_LONG:
                    if (menu_is_open()) {
                        exit_menu(s_menu_sel);   /* 菜单里长按 = 确认进入 */
                    } else if (g_cards[s_card].longp) {
                        g_cards[s_card].longp();   /* 倒计时卡长按 = 换档位 */
                    } else {
                        enter_menu();              /* 卡片里长按 = 退出回菜单 */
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
                        /* 菜单里没有双击语义：第二下照样当一次「下一项」 */
                        s_menu_sel = (s_menu_sel + 1) % CARD_COUNT;
                    } else if (g_cards[s_card].dbl) {
                        /* 倒计时卡：撤销刚才那次单击，再退出回菜单 */
                        g_cards[s_card].dbl();
                        enter_menu();
                    } else {
                        /* 其他卡没有双击：第二下当普通单击处理 */
                        if (g_cards[s_card].click) g_cards[s_card].click();
                        else enter_menu();
                    }
                    break;
                default:
                    break;
            }
        }

        /* ---- 空闲息屏（降亮能力已删）----
         * 时长由 App 设（0 = 长亮）。没有手动熄屏手势了；
         * 息屏后按任意键只唤醒（上面按键分支 continue），不会误触发动作。 */
        if (!s_screen_off && usable) {
            int sleep_sec = app_sleep_sec();
            /* 有符号比较：s_last_input 可能比本轮的 now 超大几毫秒（App 唤醒用的是"此刻"的
             * 时间），无符号相减会变成巨大值 -> 刚唤醒就立刻又息屏。 */
            if (sleep_sec > 0 && (int32_t)(now - s_last_input) > (int32_t)sleep_sec * 1000) {
                lcd_sleep();
                s_screen_off = 1;
                ESP_LOGI(TAG, "空闲 -> 息屏");
            }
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
