#include "ble.h"
#include "cards/cards.h"
#include "ble/hid.h"
#include "store/photo_store.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "host/ble_att.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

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
static uint16_t s_notify_handle = 0;
static uint16_t s_write_handle = 0;
static uint8_t  s_own_addr_type;
static int  s_connected = 0;
static int  s_authed = 0;
static char s_pin[8];
static int s_current_card = 0;
static uint32_t s_last_hb = 0;
static uint32_t s_conn_at = 0;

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

/* ---------------- GATT 访问回调 ---------------- */
/* 签名照 IDF 的 bleprph 示例：ble_gatt_access_ctxt + ctxt->om（os_mbuf） */
static int gatt_write_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return 0;

    uint8_t buf[512];
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &len) != 0) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    proto_pkt_t pkt;
    int rc = proto_decode(buf, len, &pkt);
    if (rc != 0) {
        ESP_LOGW(TAG, "包解析失败 rc=%d len=%d", rc, (int)len);
        return 0;
    }
    if (!s_authed && pkt.type != PKG_PING && pkt.type != PKG_AUTH) {
        uint8_t r = 0x02;              /* 2 = 未认证 */
        ble_send(PKG_AUTH_RESULT, &r, 1);
        ESP_LOGW(TAG, "未认证，丢弃 type=0x%02X", pkt.type);
        return 0;
    }
    ble_on_packet(&pkt);
    return 0;
}

static int gatt_notify_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)ctxt; (void)arg;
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
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                .val_handle = &s_write_handle,
            },
            {
                .uuid = &UUID_NOTIFY.u,
                .access_cb = gatt_notify_cb,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_notify_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

/* HELLO：固件版本、当前卡、支持的卡位图 —— App 用它动态生成宫格 */
static void send_hello(void)
{
    char json[192];
    snprintf(json, sizeof(json), "{\"fw\":\"0.1.0\",\"proto\":1,\"card\":%d,\"name\":\"E-Badge\",\"supportedMask\":%d,\"enabledMask\":%d}", 0, 0x7FF, 0x7FF);
    ble_send(PKG_HELLO, (const uint8_t *)json, (int)strlen(json));
}


/* 状态快照：App 拿它显示真实数据（当前卡 / 木鱼功德 / 倒计时 / 灯效 / 图库张数） */
void ble_set_current_card(int card_id)
{
    s_current_card = card_id;
}

int ble_current_card(void)
{
    return s_current_card;
}

void ble_send_state(void)
{
    char json[200];
    snprintf(json, sizeof(json),
        "{\"card\":%d,\"merit\":%d,\"timerLeft\":%d,\"timerRun\":%d,\"lamp\":%d,\"photos\":%d,\"interval\":%d}",
        s_current_card, g_state.merit, g_state.timer_left, g_state.timer_running,
        g_state.lamp_effect, photo_count(), g_state.gallery_interval);
    ble_send(PKG_STATE, (const uint8_t *)json, (int)strlen(json));
}

/* ---------------- GAP 事件 ---------------- */
static void start_adv(void);
static int gap_event(struct ble_gap_event *event, void *arg);

static void start_adv(void)
{
    static const char *name = "E-Badge";
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_DISC_LTD;
    /* 注意：之前广播里带 0x1812(HID) 会被手机系统当输入设备抢占连接，导致 App 连不上；先不放 */
    fields.name = (uint8_t *)name;
    fields.name_len = (uint8_t)strlen(name);
    fields.name_is_complete = 1;
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) { ESP_LOGE(TAG, "adv_set_fields rc=%d", rc); return; }
    struct ble_gap_adv_params params;
    memset(&params, 0, sizeof(params));
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    if (rc != 0) ESP_LOGE(TAG, "adv_start rc=%d", rc);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                s_connected = 1;
                s_authed = 0;
                s_conn_at = (uint32_t)(esp_timer_get_time() / 1000);
                hid_on_connect(s_conn_handle);
                ESP_LOGI(TAG, "已连接");
                start_adv();   /* 连接期间继续广播：随时可见，别等断开才回来 */
            } else {
                s_connected = 0;
                start_adv();
            }
            return 0;
        case BLE_GAP_EVENT_DISCONNECT:
            s_connected = 0;
            s_authed = 0;
            s_conn_at = 0;
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            hid_on_disconnect();
            ESP_LOGI(TAG, "已断开");
            start_adv();
            return 0;
        case BLE_GAP_EVENT_SUBSCRIBE:
            if (event->subscribe.attr_handle == s_notify_handle) {
                ESP_LOGI(TAG, "App 已订阅通知 handle=%d", s_notify_handle);
                send_hello();
            }
            hid_on_subscribe(event->subscribe.attr_handle);
            return 0;
        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(TAG, "MTU = %d", event->mtu.value);
            return 0;
        case BLE_GAP_EVENT_ADV_COMPLETE:
            start_adv();
            return 0;
        default:
            return 0;
    }
}

static void ble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) { ESP_LOGE(TAG, "ensure_addr rc=%d", rc); return; }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) { ESP_LOGE(TAG, "infer_auto rc=%d", rc); return; }
    /* 首选 MTU 拉大：App 请求 512 时直接接受（状态快照/图片分包都超过默认 20 字节） */
    ble_att_set_preferred_mtu(512);
    /* GAP / GATT 基本服务（0x1800 / 0x1801）—— 对照 IDF bleprph 示例 */
    ble_svc_gap_init();
    ble_svc_gatt_init();
    rc = ble_gatts_count_cfg(GATT_SVCS);
    if (rc != 0) { ESP_LOGE(TAG, "count_cfg rc=%d", rc); return; }
    rc = ble_gatts_add_svcs(GATT_SVCS);
    if (rc != 0) { ESP_LOGE(TAG, "add_svcs rc=%d", rc); return; }
    /* HID 服务（遥控器）：Report Map + Report */
    const struct ble_gatt_svc_def *hid = hid_services();
    rc = ble_gatts_count_cfg(hid);
    if (rc != 0) { ESP_LOGE(TAG, "hid count_cfg rc=%d", rc); return; }
    rc = ble_gatts_add_svcs(hid);
    if (rc != 0) { ESP_LOGE(TAG, "hid add_svcs rc=%d", rc); return; }
    start_adv();
}

/* ---------------- 初始化 ---------------- */
static void ble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    ESP_LOGE(TAG, "nimble_port_run 退出");
}

void ble_init(void)
{
    load_pin();

    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_hs_cfg.reset_cb = NULL;
    /* 链路加密：Just Works 绑定（SC），应用层再用 6 位码确认"谁能操作" */
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_our_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.sm_their_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;

    ble_svc_gap_device_name_set("E-Badge");
    nimble_port_freertos_init(ble_host_task);
}

/* ---------------- 发送 ---------------- */
static uint16_t s_tx_seq = 0;

/* ATT 单包上限：协商 MTU 512 -> 负载 509 - 协议头 7 = 502 */
#define BLE_MAX_PAYLOAD 490

int ble_send(uint8_t type, const uint8_t *payload, int len)
{
    if (!s_connected || !s_notify_handle) return -1;
    if (len > BLE_MAX_PAYLOAD) {
        ESP_LOGW(TAG, "负载 %d 超过单包上限 %d，丢弃", len, BLE_MAX_PAYLOAD);
        return -1;
    }
    uint8_t buf[PROTO_HDR_LEN + PROTO_MAX_PAYLOAD];
    int n = proto_encode(type, payload, len, s_tx_seq++, buf, sizeof(buf));
    if (n < 0) return -1;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(buf, (uint16_t)n);
    if (!om) return -1;
    int rc = ble_gatts_notify_custom(s_conn_handle, s_notify_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "notify 失败 rc=%d", rc);
        return -1;
    }
    return n;
}

int ble_connected(void) { return s_connected; }
int ble_authed(void) { return s_authed; }
void ble_set_authed(int on) { s_authed = on ? 1 : 0; if (on) s_conn_at = 0; }
const char *ble_pin(void) { return s_pin; }

void ble_tick(uint32_t now_ms)
{
    if (!s_connected) return;
    /* 连着但 60 秒都没认证过：这条连接不是我们的 App（可能是系统蓝牙），踢掉重开广播 */
    if (!s_authed && s_conn_at && (now_ms - s_conn_at) > 60000) {
        ESP_LOGW(TAG, "未认证连接超时 60s，断开");
        s_conn_at = 0;
        ble_gap_terminate(s_conn_handle, 0x13);   /* Remote User Terminated Connection */
        return;
    }
    if (now_ms - s_last_hb < 5000) return;
    s_last_hb = now_ms;
    uint8_t hb[3] = { 87, 200, 0 };
    ble_send(PKG_HEARTBEAT, hb, 3);
    ble_send_state();
}
