#include "ble.h"
#include "cards/cards.h"

#include "esp_log.h"
#include "esp_random.h"
#include "esp_nimble_hci.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <stdio.h>
#include <string.h>

static const char *TAG = "ble";

static const ble_uuid128_t UUID_SVC =
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
                     0x00, 0x00, 0x60, 0xfe, 0x00, 0x00, 0x00, 0x00);
static const ble_uuid128_t UUID_WRITE =
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
                     0x00, 0x00, 0x61, 0xfe, 0x00, 0x00, 0x00, 0x00);
static const ble_uuid128_t UUID_NOTIFY =
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
                     0x00, 0x00, 0x62, 0xfe, 0x00, 0x00, 0x00, 0x00);

static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_write_val_handle;
static uint16_t s_notify_val_handle;
static int  s_connected = 0;
static int  s_authed = 0;
static char s_pin[8];
static uint32_t s_last_hb = 0;

static void load_pin(void)
{
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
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

static int gatt_write_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_attr *attr, struct ble_gatt_ctxt *ctxt,
                         void *arg)
{
    (void)conn_handle; (void)attr; (void)arg;
    if (attr_handle != s_write_val_handle) return 0;
    if (ctxt->op == BLE_GATT_WRITE_REQ || ctxt->op == BLE_GATT_WRITE_CMD) {
        proto_pkt_t pkt;
        int rc = proto_decode(ctxt->data, cxt->data_len, &pkt);
        if (rc != 0) {
            ESP_LOGW(TAG, "包解析失败 rc=%d", rc);
            return 0;
        }
        if (!s_authed && pkt.type != PKG_PING && pkt.type != PKG_AUTH) {
            uint8_t r = 0x02;
            ble_send(PKG_AUTH_RESULT, &r, 1);
            ESP_LOGW(TAG, "未认证，丢弃 type=0x%02X", pkt.type);
            return 0;
        }
        ble_on_packet(&pkt);
    }
    return 0;
}

static int gatt_notify_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_attr *attr, struct ble_gatt_ctxt *ctxt,
                          void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)attr; (void)ctxt; (void)arg;
    return 0;
}

static const struct ble_gatt_svc_def GATT_SVCS[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_SVC.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &UUID_WRITE.u,
                .access_cb = gatt_write_cb,
                .val = { .len = 0 },
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &UUID_NOTIFY.u,
                .access_cb = gatt_notify_cb,
                .val = { .len = 0 },
                .flags = BLE_GATT_CHR_F_NOTIFY,
            },
            { 0 },
        },
    },
    { 0 },
};

static int gatt_event_handler(struct ble_gatt_event *event, void *arg)
{
    (void)arg;
    switch (event->event) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                s_connected = 1;
                s_authed = 0;
                ESP_LOGI(TAG, "已连接");
            } else {
                s_connected = 0;
                esp_ble_gap_adv_start();
            }
            break;
        case BLE_GAP_EVENT_DISCONNECT:
            s_connected = 0;
            s_authed = 0;
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            ESP_LOGI(TAG, "已断开");
            esp_ble_gap_adv_start();
            break;
        case BLE_GAP_EVENT_SUBSCRIBE:
            if (event->subscribe.attr_handle == s_notify_val_handle) {
                ESP_LOGI(TAG, "App 订阅了通知");
            }
            break;
        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(TAG, "MTU = %d", event->mtu.value);
            break;
        default:
            break;
    }
    return 0;
}

static void ble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) { ESP_LOGE(TAG, "ensure_addr rc=%d", rc); return; }
    rc = ble_hs_util_ensure_id_addr();
    if (rc != 0) { ESP_LOGE(TAG, "ensure_id_addr rc=%d", rc); return; }
    rc = ble_gatts_count_cfg(GATT_SVCS);
    if (rc != 0) { ESP_LOGE(TAG, "count_cfg rc=%d", rc); return; }
    rc = ble_gatts_add_svcs(GATT_SVCS);
    if (rc != 0) { ESP_LOGE(TAG, "add_svcs rc=%d", rc); return; }
    rc = ble_gatts_start();
    if (rc != 0) { ESP_LOGE(TAG, "gatts_start rc=%d", rc); return; }
    if (ble_gatts_find_chr_idx(GATT_SVCS, 0, &UUID_WRITE.u, &s_write_val_handle) != 0) {
        ESP_LOGE(TAG, "找不到写特征");
    }
    if (ble_gatts_find_chr_idx(GATT_SVCS, 0, &UUID_NOTIFY.u, &s_notify_val_handle) != 0) {
        ESP_LOGE(TAG, "找不到通知特征");
    }
    esp_ble_gap_adv_start();
}

static void ble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    ESP_LOGE(TAG, "nimble_port_run 退出");
}

void ble_init(void)
{
    load_pin();

    ESP_ERROR_CHECK(esp_nimble_hci_init());

    ble_hs_cfg.gatts_register_cb = gatt_event_handler;
    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_hs_cfg.reset_cb = NULL;

    nimble_port_init();
    ble_gatts_device_name_set("E-Badge");

    nimble_port_freertos_init(ble_host_task, NULL);
    nimble_port_freertos_sched_enable();
}

int ble_send(uint8_t type, const uint8_t *payload, int len)
{
    if (!s_connected) return -1;
    uint8_t buf[PROTO_HDR_LEN + 256];
    int n = proto_encode(type, payload, len, s_tx_seq++, buf, sizeof(buf));
    if (n < 0) return -1;
    struct os_mbuf *om = os_mbuf_from_flat_data(buf, (uint16_t)n);
    if (!om) return -1;
    int rc = ble_gatts_notify_custom(s_conn_handle, s_notify_val_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "notify 失败 rc=%d", rc);
        os_mbuf_free_chain(om);
        return -1;
    }
    return n;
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
    uint8_t hb[3] = { 87, 200, 0 };
    ble_send(PKG_HEARTBEAT, hb, 3);
}
