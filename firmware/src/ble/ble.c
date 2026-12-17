#include "ble.h"
#include "cards/cards.h"

#include "esp_bluedroid.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "esp_random.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "ble";

/* 我们的 128 位 UUID：fe60/fe61/fe62 */
static const uint8_t UUID_SVC[16] = {
    0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
    0x00, 0x00, 0x60, 0xfe, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t UUID_WRITE[16] = {
    0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
    0x00, 0x00, 0x61, 0xfe, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t UUID_NOTIFY[16] = {
    0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
    0x00, 0x00, 0x62, 0xfe, 0x00, 0x00, 0x00, 0x00,
};

static uint16_t s_service_handle;
static uint16_t s_write_handle;
static uint16_t s_notify_handle;
static uint16_t s_conn_id;

static int  s_connected = 0;
static int  s_authed = 0;
static uint16_t s_tx_seq = 0;
static char s_pin[8];
static uint32_t s_last_hb = 0;

static esp_ble_gatts_cb s_gatts_cb;
static esp_gap_ble_api_event_t s_gap_event;

/* ---------------- PIN ---------------- */
static void load_pin(void)
{
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs init failed: %s", esp_err_to_name(err));
        snprintf(s_pin, sizeof(s_pin), "%06u", (unsigned)(esp_random() % 1000000));
        return;
    }
    nvs_handle_t h;
    if (nvs_open("ebadge", NVS_READWRITE, &h) != ESP_OK) {
        snprintf(s_pin, sizeof(s_pin), "%06u", (unsigned)(esp_random() % 1000000));
        return;
    }
    size_t len = sizeof(s_pin);
    if (nvs_get_str(h, "pin", s_pin, &len) != ESP_OK) {
        snprintf(s_pin, sizeof(s_pin), "%06u", (unsigned)(esp_random() % 1000000));
        nvs_set_str(h, "pin", s_pin);
        nvs_commit(h);
    }
    nvs_close(h);
    ESP_LOGI(TAG, "配对码 %s", s_pin);
}

/* ---------------- 发送 ---------------- */
int ble_send(uint8_t type, const uint8_t *payload, int len)
{
    if (!s_connected) return -1;
    uint8_t buf[PROTO_HDR_LEN + 256];
    int n = proto_encode(type, payload, len, s_tx_seq++, buf, sizeof(buf));
    if (n < 0) return -1;
    esp_ble_gatts_send_indicate(s_conn_id, s_notify_handle, n, buf, false);
    return n;
}

static void send_hello(void)
{
    char json[192];
    snprintf(json, sizeof(json),
             "{\"fw\":\"0.1.0\",\"proto\":1,\"card\":%d,\"name\":\"E-Badge\","
             "\"supportedMask\":%d,\"enabledMask\":%d}",
             0, 0x7FF, 0x7FF);
    ble_send(PKG_HELLO, (const uint8_t *)json, (int)strlen(json));
}

/* ---------------- 写特征回调 ---------------- */
static void gatt_write_event(uint8_t type, void *data, uint16_t len)
{
    proto_pkt_t pkt;
    int rc = proto_decode((const uint8_t *)data, len, &pkt);
    if (rc != 0) {
        ESP_LOGW(TAG, "包解析失败 rc=%d len=%u", rc, len);
        return;
    }
    if (!s_authed && pkt.type != PKG_PING && pkt.type != PKG_AUTH) {
        uint8_t r = 0x02;   /* 未认证 */
        ble_send(PKG_AUTH_RESULT, &r, 1);
        ESP_LOGW(TAG, "未认证，丢弃 type=0x%02X", pkt.type);
        return;
    }
    ble_on_packet(&pkt);
}

/* ---------------- GATTS 事件 ---------------- */
static void gatts_event_handler(struct esp_gatts_esp_event *e, void *arg)
{
    (void)arg;
    switch (e->esp_gatts_cb_event) {
        case ESP_GATTS_REG_EVT:
            break;
        case ESP_GATTS_WRITE_EVT: {
            esp_gatts_write_evt_t *w = (esp_gatts_write_evt_t *)e;
            if (w->handle == s_write_handle) {
                gatt_write_event(w->type, w->write.blob, w->write.len);
            }
            break;
        }
        case ESP_GATTS_CONF_EVT: {
            esp_gatts_conf_evt_t *c = (esp_gatts_conf_evt_t *)e;
            if (c->conf == ESP_GATTS_CONF_EVT_CONN_REG) {
                s_conn_id = c->conn_id;
                s_connected = 1;
                s_authed = 0;      /* 新连接要重新认证 */
                ESP_LOGI(TAG, "已连接");
                send_hello();
            } else if (c->conf == ESP_GATTS_CONF_EVT_DISCONN) {
                s_connected = 0;
                s_authed = 0;
                ESP_LOGI(TAG, "已断开");
            }
            break;
        }
        default:
            break;
    }
}

/* ---------------- GAP 事件 ---------------- */
static void gap_event_handler(esp_gap_ble_api_event_t *e, void *arg)
{
    (void)arg;
    switch (e->event) {
        case ESP_GAP_BLE_ADV_START: {
            esp_ble_adv_data_t adv;
            memset(&adv, 0, sizeof(adv));
            adv.flags = ESP_BLE_ADV_FLAG_USE | ESP_BLE_ADV_FLAG_LEGACY_NAME;
            uint8_t name[] = "E-Badge";
            adv.name = name;
            adv.name_len = sizeof(name) - 1;
            adv.service_data_size = 16;
            adv.service_data = (uint8_t *)UUID_SVC;
            esp_ble_gap_config_adv_data_raw(&adv);
            break;
        }
        case ESP_GAP_BLE_ADV_START: {
            esp_ble_adv_params_t params;
            memset(&params, 0, sizeof(params));
            params.adv_mode = ESP_BLE_ADV_MODE_ADV_OR_DISCONNECT;
            params.adv_data_present = ESP_BLE_ADV_DATA_PRESENT;
            params.adv_data_privacy = 0;
            params.adv_intv_min = 40;
            params.adv_intv_max = 60;
            params.adv_period_min = 0;
            params.adv_period_max = 0;
            esp_ble_gap_start_adv(&params);
            break;
        }
        case ESP_GAP_BLE_ADV_END:
            break;
        case ESP_GAP_BLE_NGAP_ADV_REPORT: {
            /* 不做扫描过滤，先看能不能连上 */
            break;
        }
        case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
            esp_ble_gap_start_advertising();
            break;
        default:
            break;
    }
}

/* ---------------- 对外 ---------------- */
void ble_init(void)
{
    load_pin();

    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());
    s_gap_event = (esp_gap_ble_api_event_t)gap_event_handler;
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(&s_gap_event));

    s_gatts_cb.gatts_cb = gatts_event_handler;
    ESP_ERROR_CHECK(esp_ble_gatts_register_callback(&s_gatts_cb));

    esp_gatt_service_t svc = {
        .uuid = { .len = 16, .uuid = UUID_SVC },
        .primary_service = true,
    };
    ESP_ERROR_CHECK(esp_ble_gatts_create_service(svc, 4, &s_service_handle));

    /* 写特征 */
    esp_gatt_char_t wc = {
        .uuid = { .len = 16, .uuid = UUID_WRITE },
        .property = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NO_RSP,
        .value = { .len = 0 },
        .perm = ESP_GATT_PERM_WRITE,
    };
    ESP_ERROR_CHECK(esp_ble_gatts_add_char(s_service_handle, &wc, &s_write_handle));

    /* 通知特征 */
    esp_gatt_char_t nc = {
        .uuid = { .len = 16, .uuid = UUID_NOTIFY },
        .property = ESP_GATT_CHAR_PROP_BIT_NOTIFY,
        .value = { .len = 0 },
        .perm = ESP_GATT_PERM_READ,
    };
    ESP_ERROR_CHECK(esp_ble_gatts_add_char(s_service_handle, &nc, &s_notify_handle));

    ESP_ERROR_CHECK(esp_ble_gatts_start_service(s_service_handle));
}

int ble_connected(void) { return s_connected; }
int ble_authed(void) { return s_authed; }
void ble_set_authed(int on) { s_authed = on ? 1 : 0; }
const char *ble_pin(void) { return s_pin; }

void ble_tick(uint32_t now_ms)
{
    if (!s_connected) return;
    if (now_ms - s_last_hb < 5000) return;
    s_last_hb = now_ms;
    uint8_t hb[3];
    hb[0] = 87;                                   /* 电量（占位） */
    hb[1] = 200; hb[2] = 0;                       /* 剩余空间 KB（占位） */
    ble_send(PKG_HEARTBEAT, hb, 3);
}
