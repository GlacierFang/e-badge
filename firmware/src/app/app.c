/* BLE 协议包处理 */
#include "app.h"
#include "app/jsonlite.h"
#include "ble/ble.h"
#include "ble/proto.h"
#include "cards/cards.h"
#include "store/photo_store.h"
#include "store/photo_task.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "app";

static int s_idle_sec = 60;   /* 空闲降亮（秒）：到点切暗色板 */
static int s_sleep_sec = 0;   /* 空闲息屏（秒）：0 = 长亮（App 控制，2026-12-26） */

void app_init(void)
{
    s_idle_sec = 60;
    s_sleep_sec = 0;
}

/* main.c 提供：切卡 / 亮屏 */
void ui_set_card(int card_id);
void ui_wake_screen(void);

void app_set_card(int card_id)
{
    ui_set_card(card_id);
}

void app_set_idle(int sec)
{
    s_idle_sec = sec;
    ESP_LOGI(TAG, "空闲降亮 = %d 秒", sec);
}

int app_idle_sec(void)
{
    return s_idle_sec;
}

void app_set_sleep(int sec)
{
    s_sleep_sec = sec;
    ESP_LOGI(TAG, "空闲息屏 = %d 秒（0=长亮）", sec);
}

int app_sleep_sec(void)
{
    return s_sleep_sec;
}

void ble_on_packet(const proto_pkt_t *pkt)
{
    char json[256];
    int len = (int)pkt->len;
    if (len > 255) len = 255;

    ESP_LOGI(TAG, "RX 包 type=0x%02X len=%d", pkt->type, (int)len);
    switch (pkt->type) {
        case PKG_PING: {
            /* App 的连接预热 / 「唤醒屏幕」按钮都发 PING：到这儿就把屏点亮 */
            ui_wake_screen();
            uint8_t r = 1;
            ble_send(PKG_STATUS, &r, 1);
            break;
        }
        case PKG_SET_TIME: {
            if (pkt->len >= 6) {
                uint32_t unix = (uint32_t)pkt->payload[0] | ((uint32_t)pkt->payload[1] << 8) |
                                ((uint32_t)pkt->payload[2] << 16) | ((uint32_t)pkt->payload[3] << 24);
                int tz = (int)(pkt->payload[4] | (pkt->payload[5] << 8));
                struct timeval tv = { .tv_sec = (time_t)unix, .tv_usec = 0 };
                settimeofday(&tv, NULL);
                ESP_LOGI(TAG, "对时 unix=%u tz=%d", unix, tz);
            }
            break;
        }
        case PKG_SET_WEATHER: {
            if (len >= (int)sizeof(json)) {
                ESP_LOGW(TAG, "包过长 type=0x%02X len=%d（上限 %d），丢弃", pkt->type, len, (int)sizeof(json));
                break;
            }
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            int v;
            if (json_int(json, "temp", &v)) g_state.temp_c = v;
            if (json_int(json, "code", &v)) g_state.weather_code = v;
            if (json_int(json, "isDay", &v)) g_state.is_day = v;
            if (json_int(json, "moon", &v)) g_state.moon_phase = v;
            /* 只有真的收到 App 的天气包，才允许显示天气内容（否则显示「未同步」） */
            g_state.weather_valid = 1;
            break;
        }
        case PKG_SET_CARD: {
            ui_wake_screen();
            if (pkt->len >= 1) app_set_card(pkt->payload[0]);
            break;
        }
        case PKG_SET_CARDS_MASK: {
            ui_wake_screen();
            /* 卡片掩码已废弃（11 张卡永远全部在循环里）；这条包现在只带图库切换间隔（payload[2..3]） */
            if (pkt->len >= 4) {
                uint16_t iv = (uint16_t)(pkt->payload[2] | (pkt->payload[3] << 8));
                if (iv > 0) g_state.gallery_interval = iv;
                ESP_LOGI(TAG, "图库间隔=%us", iv);
            }
            break;
        }
        case PKG_SET_IDLE: {
            /* 兼容：老 App 只发 2 字节（降亮秒数）；新 App 再跟 2 字节息屏秒数（0=长亮） */
            if (pkt->len >= 2) {
                uint16_t sec = (uint16_t)(pkt->payload[0] | (pkt->payload[1] << 8));
                app_set_idle(sec);
            }
            if (pkt->len >= 4) {
                uint16_t ss = (uint16_t)(pkt->payload[2] | (pkt->payload[3] << 8));
                app_set_sleep(ss);
            }
            break;
        }
        case PKG_SET_LAMP: {
            ui_wake_screen();
            if (pkt->len >= 5) {
                g_state.lamp_effect = pkt->payload[0];
                g_state.lamp_color = (pkt->payload[1] << 16) | (pkt->payload[2] << 8) | pkt->payload[3];
                g_state.lamp_brightness = pkt->payload[4] > 100 ? 100 : pkt->payload[4];
                ESP_LOGI(TAG, "氛围灯：效果 %d 颜色 #%06X 亮度 %d",
                         g_state.lamp_effect, g_state.lamp_color, g_state.lamp_brightness);
            }
            break;
        }
        case PKG_SET_IMG_META: {
            ui_wake_screen();
            if (len >= (int)sizeof(json)) {
                ESP_LOGW(TAG, "包过长 type=0x%02X len=%d（上限 %d），丢弃", pkt->type, len, (int)sizeof(json));
                break;
            }
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            char name[32] = {0};
            int size = 0, crc = 0;
            if (json_str(json, "name", name, sizeof(name)) < 0) {
                ESP_LOGW(TAG, "收图元数据缺 name");
                break;
            }
            json_int(json, "size", &size);
            json_int(json, "crc32", &crc);
            /* 只入队，FAT 的活儿交给存储任务 —— BLE 回调里做 FAT 写会堵住 ATT 应答 */
            if (size <= 0 || photo_task_push_meta(name, (uint32_t)size, (uint32_t)crc) != 0) {
                ESP_LOGW(TAG, "收图元数据入队失败");
            }
            break;
        }
        case PKG_IMG_CHUNK: {
            /* 只入队：写盘、校验、改名、回执都在存储任务里做 */
            if (photo_task_push_chunk(pkt->payload, (int)pkt->len) != 0) {
                ESP_LOGW(TAG, "图片块入队失败（队列满？）");
                uint8_t prog[4] = { 2, 0, 0, 0 };
                ble_send(PKG_IMG_PROGRESS, prog, 4);
            }
            break;
        }
        case PKG_PHOTO_REQ: {
            /* App 请求读回图片的一段：{"name":"x.jpg","off":0,"len":480} */
            if (len >= (int)sizeof(json)) {
                ESP_LOGW(TAG, "图片请求过长，丢弃");
                break;
            }
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            char name[32] = {0};
            int off = 0, want = 0;
            if (json_str(json, "name", name, sizeof(name)) < 0) {
                ESP_LOGW(TAG, "图片请求缺 name");
                break;
            }
            json_int(json, "off", &off);
            json_int(json, "len", &want);
            if (want <= 0) want = 480;
            if (photo_task_push_read(name, (uint32_t)off, (uint32_t)want) != 0) {
                ESP_LOGW(TAG, "图片读取请求入队失败");
                /* 也要回一句（空包 = 结束），否则 App 会一直等 */
                uint8_t empty[8];
                memset(empty, 0, sizeof(empty));
                ble_send(PKG_PHOTO_DATA, empty, 8);
            }
            break;
        }
        case PKG_DEL_PHOTO: {
            if (len >= (int)sizeof(json)) {
                ESP_LOGW(TAG, "包过长 type=0x%02X len=%d（上限 %d），丢弃", pkt->type, len, (int)sizeof(json));
                break;
            }
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            char name[32];
            if (json_str(json, "name", name, sizeof(name)) >= 0) {
                if (photo_delete(name) == 0) {
                    ESP_LOGI(TAG, "已删除图片 %s", name);
                    ble_send_state();
                }
            }
            break;
        }
        case PKG_PHOTO_LIST: {
            /* payload[0] = 页号（从 0 开始，每页 12 个名字） */
            int page = (pkt->len >= 1) ? pkt->payload[0] : 0;
            if (page < 0) page = 0;
            /* 这些缓冲不能放栈上：GATT 回调跑在 nimble_host 任务栈里，
             * 再叠加收包缓冲与发包缓冲会爆栈（Stack protection fault）。 */
            char *names = (char *)malloc(512);
            char *out = (char *)malloc(640);
            if (!names || !out) {
                if (names) free(names);
                if (out) free(out);
                ESP_LOGW(TAG, "内存不足，回图库名单失败");
                break;
            }
            photo_names_page(names, 512, page * 12, 12);
            snprintf(out, 640,
                     "{\"total\":%d,\"page\":%d,\"names\":\"%s\"}",
                     photo_count(), page, names);
            ble_send(PKG_PHOTO_LIST, (const uint8_t *)out, (int)strlen(out));
            free(names);
            free(out);
            break;
        }
        case PKG_SET_TIMER: {
            ui_wake_screen();
            if (pkt->len >= 2) {
                int sec = (pkt->payload[0] << 8) | pkt->payload[1];
                if (sec > 0) {
                    g_state.timer_total = sec;
                    g_state.timer_left = sec;
                    g_state.timer_running = 0;
                    ESP_LOGI(TAG, "倒计时设为 %d 秒", sec);
                }
            }
            break;
        }
        default:
            ESP_LOGW(TAG, "未处理的包 type=0x%02X", pkt->type);
            break;
    }
}
