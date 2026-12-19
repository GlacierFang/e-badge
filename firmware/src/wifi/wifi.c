#include "wifi.h"
#include "app/app.h"
#include "ble/ble.h"
#include "ble/proto.h"
#include "cards/cards.h"

#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "lwip/apps/sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "wifi";

#define WEATHER_TTL_MS   (30 * 60 * 1000)   /* 天气 30 分钟算陈旧 */
#define REFRESH_DEFAULT  1800              /* 默认 30 分钟取一次 */

static char  s_ssid[64];
static char  s_pwd[64];
static int   s_lat = 399042;      /* 定点整数 ×10000 */
static int   s_lon = 1164074;
static int   s_refresh_sec = REFRESH_DEFAULT;
static int   s_connected = 0;
static int   s_have_ip = 0;
static uint32_t s_last_fetch = 0;
static uint32_t s_last_try = 0;
static uint32_t s_backoff = 5000;

static void report_net(int state, const char *reason)
{
    char json[192];
    snprintf(json, sizeof(json),
             "{\"state\":%d,\"ssid\":\"%s\",\"reason\":\"%s\"}", state, s_ssid, reason ? reason : "");
    ble_send(PKG_NET_STATUS, (const uint8_t *)json, (int)strlen(json));
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = 0;
        s_have_ip = 0;
        int rsn = 0;
        if (data) rsn = ((const wifi_event_sta_disconnected_t *)data)->reason;
        const char *why = "连接失败";
        if (rsn == 201) why = "找不到这个 Wi-Fi（检查 SSID / 2.4GHz）";
        else if (rsn == 15 || rsn == 204 || rsn == 202 || rsn == 2 || rsn == 205) why = "密码错误或认证失败";
        ESP_LOGI(TAG, "Wi-Fi 断开 reason=%d", rsn);
        report_net(2, why);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        s_connected = 1;
        s_have_ip = 1;
        ESP_LOGI(TAG, "拿到 IP " IPSTR, IP2STR(&e->ip_info.ip));
        report_net(1, "");
    }
}

/* 读 NVS 里的 Wi-Fi 配置 */
static void load_cfg(void)
{
    nvs_handle_t h;
    if (nvs_open("ebadge", NVS_READONLY, &h) != ESP_OK) return;
    size_t len = sizeof(s_ssid);
    if (nvs_get_str(h, "ssid", s_ssid, &len) != ESP_OK) s_ssid[0] = 0;
    len = sizeof(s_pwd);
    if (nvs_get_str(h, "pwd", s_pwd, &len) != ESP_OK) s_pwd[0] = 0;
    int32_t v;
    if (nvs_get_i32(h, "lat", &v) == ESP_OK) s_lat = (int)v;
    if (nvs_get_i32(h, "lon", &v) == ESP_OK) s_lon = (int)v;
    if (nvs_get_i32(h, "refresh", &v) == ESP_OK && v > 0) s_refresh_sec = (int)v;
    nvs_close(h);
}

static int s_inited = 0;

/* 真正把 Wi-Fi 拉起来（只在第一次调用时初始化协议栈） */
static void wifi_boot(void)
{
    if (s_inited) {
        wifi_config_t wc = { 0 };
        strncpy((char *)wc.sta.ssid, s_ssid, sizeof(wc.sta.ssid) - 1);
        strncpy((char *)wc.sta.password, s_pwd, sizeof(wc.sta.password) - 1);
        esp_wifi_set_config(WIFI_IF_STA, &wc);
        esp_wifi_connect();
        return;
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL, NULL);

    wifi_config_t wc = { 0 };
    strncpy((char *)wc.sta.ssid, s_ssid, sizeof(wc.sta.ssid) - 1);
    strncpy((char *)wc.sta.password, s_pwd, sizeof(wc.sta.password) - 1);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));

    ESP_LOGI(TAG, "Wi-Fi 已启动 ssid=%s", s_ssid);
    s_inited = 1;
}

void wifi_init(void)
{
    load_cfg();
    if (!s_ssid[0]) {
        ESP_LOGI(TAG, "没有配过 Wi-Fi，兜底取数不启用");
        return;
    }
    wifi_boot();
}

/* App 通过 BLE 下发了新的 Wi-Fi 配置：重读 NVS 并立刻生效，不用重启 */
void wifi_apply(void)
{
    load_cfg();
    if (!s_ssid[0]) return;
    report_net(0, "");   /* 已保存，开始连接 */
    s_last_try = 0;
    s_backoff = 5000;
    s_last_fetch = 0;
    wifi_boot();
}

int wifi_weather_stale(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    return (now - s_last_fetch) > WEATHER_TTL_MS;
}

/* NTP 对时（时区固定 Asia/Shanghai -> 设备用本地时区） */
static void sync_time(void)
{
    /* 用 lwip 自带的 sntp（esp_sntp 组件在 IDF 5.x 已外置，不在核心里 —— 会让 CI 去联网拉） */
    /* 时区：newlib 的 TZ 环境变量，CST-8 = UTC+8 */
    setenv("TZ", "CST-8", 1);
    tzset();
    sntp_init();
    ESP_LOGI(TAG, "NTP 已启动（lwip sntp）");
}

/* 取天气：Open-Meteo（免 Key） */
static void fetch_weather(void)
{
    char url[320];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast"
             "?latitude=%d.%02d&longitude=%d.%02d"
             "&current=temperature_2m,weather_code,is_day"
             "&daily=sunrise,sunset,moon_phase"
             "&timezone=Asia%%2FShanghai&forecast_days=1",
             s_lat / 10000, abs(s_lat % 10000),
             s_lon / 10000, abs(s_lon % 10000));

    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (!cli) return;

    if (esp_http_client_open(cli, 0) != ESP_OK) {
        esp_http_client_cleanup(cli);
        return;
    }
    esp_http_client_fetch_headers(cli);
    char body[2048];
    int total = 0;
    int len;
    while ((len = esp_http_client_read(cli, body + total, sizeof(body) - 1 - total)) > 0) {
        total += len;
        if (total >= (int)sizeof(body) - 1) break;
    }
    body[total] = 0;
    esp_http_client_cleanup(cli);

    cJSON *root = cJSON_Parse(body);
    if (!root) {
        ESP_LOGW(TAG, "天气 JSON 解析失败");
        return;
    }
    cJSON *cur = cJSON_GetObjectItem(root, "current");
    if (cur) {
        cJSON *t = cJSON_GetObjectItem(cur, "temperature_2m");
        cJSON *wc = cJSON_GetObjectItem(cur, "weather_code");
        cJSON *isd = cJSON_GetObjectItem(cur, "is_day");
        if (t && cJSON_IsNumber(t)) g_state.temp_c = (int)t->valueint;
        if (wc && cJSON_IsNumber(wc)) g_state.weather_code = (int)wc->valueint;
        if (isd && cJSON_IsNumber(isd)) g_state.is_day = (int)isd->valueint;
    }
    cJSON *daily = cJSON_GetObjectItem(root, "daily");
    if (daily) {
        cJSON *mp = cJSON_GetObjectItem(daily, "moon_phase");
        if (mp && cJSON_IsNumber(mp)) g_state.moon_phase = (int)(mp->valuedouble * 100);
    }
    cJSON_Delete(root);
    s_last_fetch = (uint32_t)(esp_timer_get_time() / 1000);
    ESP_LOGI(TAG, "天气已更新 temp=%d code=%d", g_state.temp_c, g_state.weather_code);
}

void wifi_tick(uint32_t now_ms)
{
    if (!s_ssid[0]) return;

    if (!s_connected) {
        /* 没连上：退避重连 */
        if (now_ms - s_last_try >= s_backoff) {
            s_last_try = now_ms;
            s_backoff = s_backoff * 2 > 60000 ? 60000 : s_backoff * 2;
            esp_wifi_connect();
        }
        return;
    }
    s_backoff = 5000;

    if (!s_have_ip) return;

    /* 连上了：按间隔取数 */
    if (now_ms - s_last_fetch >= (uint32_t)s_refresh_sec * 1000) {
        sync_time();
        fetch_weather();
    }
}
