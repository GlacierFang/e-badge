/* BLE 协议包处理 */
#include "app.h"
#include "app/jsonlite.h"
#include "ble/ble.h"
#include "ble/proto.h"
#include "cards/cards.h"
#include "store/photo_store.h"
#include "wifi/wifi.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "app";

static int s_idle_sec = 60;

void app_init(void)
{
    s_idle_sec = 60;
}

/* main.c 提供：切卡 */
void ui_set_card(int card_id);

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

static void on_auth(const proto_pkt_t *pkt)
{
    char json[64];
    int len = (int)pkt->len;
    if (len > 63) len = 63;
    memcpy(json, pkt->payload, (size_t)len);
    json[len] = 0;
    char given[16] = {0};
    if (pkt->len == 6) {
        /* 新格式：6 位数字 ASCII 裸载荷（省掉 JSON 与 MTU 依赖） */
        int ok = 1;
        for (int i = 0; i < 6; i++) {
            if (pkt->payload[i] < '0' || pkt->payload[i] > '9') { ok = 0; break; }
        }
        if (ok) memcpy(given, pkt->payload, 6);
    }
    if (!given[0]) json_str(json, "pin", given, sizeof(given));

    uint8_t res;
    if (given[0] && strcmp(given, ble_pin()) == 0) {
        ble_set_authed(1);
        res = 0;
        ESP_LOGI(TAG, "配对成功");
    } else {
        res = 1;
        ESP_LOGW(TAG, "配对码错误");
    }
    ble_send(PKG_AUTH_RESULT, &res, 1);
}

void ble_on_packet(const proto_pkt_t *pkt)
{
    char json[256];
    int len = (int)pkt->len;
    if (len > 255) len = 255;

    switch (pkt->type) {
        case PKG_PING: {
            uint8_t r = 1;
            ble_send(PKG_STATUS, &r, 1);
            break;
        }
        case PKG_AUTH:
            on_auth(pkt);
            break;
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
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            int v;
            if (json_int(json, "temp", &v)) g_state.temp_c = v;
            if (json_int(json, "code", &v)) g_state.weather_code = v;
            if (json_int(json, "isDay", &v)) g_state.is_day = v;
            if (json_int(json, "moon", &v)) g_state.moon_phase = v;
            break;
        }
        case PKG_SET_TEXT: {
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            char text[64];
            if (json_str(json, "text", text, sizeof(text)) >= 0) {
                strncpy(g_state.text, text, sizeof(g_state.text) - 1);
                g_state.text[sizeof(g_state.text) - 1] = 0;
            }
            break;
        }
        case PKG_SET_CARD: {
            if (pkt->len >= 1) app_set_card(pkt->payload[0]);
            break;
        }
        case PKG_SET_CARDS_MASK: {
            /* 卡片掩码已废弃（11 张卡永远全部在循环里）；这条包现在只带图库切换间隔（payload[2..3]） */
            if (pkt->len >= 4) {
                uint16_t iv = (uint16_t)(pkt->payload[2] | (pkt->payload[3] << 8));
                if (iv > 0) g_state.gallery_interval = iv;
                ESP_LOGI(TAG, "图库间隔=%us", iv);
            }
            break;
        }
        case PKG_SET_IDLE: {
            if (pkt->len >= 2) {
                uint16_t sec = (uint16_t)(pkt->payload[0] | (pkt->payload[1] << 8));
                app_set_idle(sec);
            }
            break;
        }
        case PKG_SET_LAMP: {
            if (pkt->len >= 5) {
                g_state.lamp_effect = pkt->payload[0];
                g_state.lamp_color = (pkt->payload[1] << 16) | (pkt->payload[2] << 8) | pkt->payload[3];
                g_state.lamp_brightness = pkt->payload[4];
            }
            break;
        }
        case PKG_SET_IMG_META: {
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
            if (size <= 0 || photo_begin(name, (uint32_t)size, (uint32_t)crc) != 0) {
                ESP_LOGW(TAG, "开始收图失败");
            }
            break;
        }
        case PKG_IMG_CHUNK: {
            /* 回进度：prog[0]=状态(0 收集中/1 完成/2 失败)，prog[1..2]=已收字节数低 16 位 LE */
            uint8_t prog[3] = { 0, 0, 0 };
            if (photo_write(pkt->payload, (int)pkt->len) != 0) {
                ESP_LOGW(TAG, "写图片块失败");
                photo_abort();
                prog[0] = 2;
            } else if (photo_upload_done()) {
                int rc = photo_commit();
                if (rc == 0) {
                    prog[0] = 1;
                    ESP_LOGI(TAG, "图片已保存，共 %d 张", photo_count());
                    ble_send_state();
                } else {
                    prog[0] = 2;
                    ESP_LOGW(TAG, "图片校验/保存失败 rc=%d", rc);
                }
            }
            uint32_t w = photo_written();
            prog[1] = (uint8_t)(w & 0xFF);
            prog[2] = (uint8_t)((w >> 8) & 0xFF);
            ble_send(PKG_IMG_PROGRESS, prog, 3);
            break;
        }
        case PKG_DEL_PHOTO: {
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
            char names[300];
            photo_names_page(names, sizeof(names), page * 12, 12);
            char out[340];
            snprintf(out, sizeof(out),
                     "{\"total\":%d,\"page\":%d,\"names\":\"%s\"}",
                     photo_count(), page, names);
            ble_send(PKG_PHOTO_LIST, (const uint8_t *)out, (int)strlen(out));
            break;
        }
        case PKG_SET_TIMER: {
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
        case PKG_SET_WIFI: {
            memcpy(json, pkt->payload, (size_t)len);
            json[len] = 0;
            char ssid[64], pwd[64];
            if (json_str(json, "ssid", ssid, sizeof(ssid)) >= 0) {
                json_str(json, "pwd", pwd, sizeof(pwd));
                nvs_handle_t h;
                if (nvs_open("ebadge", NVS_READWRITE, &h) == ESP_OK) {
                    nvs_set_str(h, "ssid", ssid);
                    nvs_set_str(h, "pwd", pwd);
                    int v;
                    if (json_int(json, "lat", &v)) nvs_set_i32(h, "lat", v);
                    if (json_int(json, "lon", &v)) nvs_set_i32(h, "lon", v);
                    if (json_int(json, "refreshSec", &v) && v > 0) nvs_set_i32(h, "refresh", v);
                    nvs_commit(h);
                    nvs_close(h);
                    ESP_LOGI(TAG, "Wi-Fi 已保存");
                    wifi_apply();
                }
            }
            break;
        }
        default:
            ESP_LOGW(TAG, "未处理的包 type=0x%02X", pkt->type);
            break;
    }
}
