#include "ble.h"
#include "cards/cards.h"
#include "ble/hid.h"
#include "store/photo_store.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "host/ble_att.h"
#include "nimble/nimble_opt.h"   /* 先于 ble_sm.h：定义 NIMBLE_BLE_SM（来自 CONFIG_BT_NIMBLE_SM_*） */
#include "host/ble_sm.h"
#include "host/ble_store.h"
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
#include <stdlib.h>
#include <string.h>

static const char *TAG = "ble";

/* SMP/HCI 错误码 -> 可读串（用字面量，避免不同 nimble 版本的常量名差异） */
static const char *sm_err_str(int st)
{
    switch (st) {
    case 0x00: return "OK";
    case 0x01: return "PASSKEY";
    case 0x02: return "OOB";
    case 0x03: return "AUTHREQ";
    case 0x04: return "CONFIRM_MISMATCH";
    case 0x05: return "PAIR_NOT_SUPP";
    case 0x06: return "ENC_KEY_SZ";
    case 0x07: return "CMD_NOT_SUPP";
    case 0x08: return "UNSPECIFIED";
    case 0x09: return "REPEATED";
    case 0x0a: return "INVAL";
    case 0x0b: return "DHKEY";
    case 0x0c: return "NUMCMP";
    case 0x0d: return "ALREADY";
    case 0x0e: return "CROSS_TRANS";
    case 0x0f: return "KEY_REJ";
    default:   return "?";
    }
}

static const ble_uuid128_t UUID_SVC =
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
                     0x00, 0x00, 0x60, 0xfe, 0x00, 0x00, 0x00, 0x00);
static const ble_uuid128_t UUID_WRITE =
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
                     0x00, 0x00, 0x61, 0xfe, 0x00, 0x00, 0x00, 0x00);
static const ble_uuid128_t UUID_NOTIFY =
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x10,
                     0x00, 0x00, 0x62, 0xfe, 0x00, 0x00, 0x00, 0x00);

static uint16_t s_notify_handle = 0;
static uint16_t s_write_handle = 0;
static uint8_t  s_own_addr_type;
static char s_pin[8];
static char s_code[8];      /* 配对码页当前显示的数字 */
static int  s_numcmp = 0;   /* 1=数字比对模式（显示协议栈给的 numcmp） */
static int s_current_card = 0;
static uint32_t s_pin_num = 0;
static int s_paired = 0;
static int s_justworks = 0;      /* 已降级为 Just Works（手机不接受 MITM/passkey） */
static int s_passkey_seen = 0;
static int s_ev_last = -1;    /* 最近一个 GAP 事件号（配对页上显示，免盯串口） */
static int s_ev_count = 0;    /* 开机以来收到的 GAP 事件总数 */
static int s_ev_stat = -1;
static int s_sec_rc = -99;    /* 最近一次 ble_gap_security_initiate 的返回码 */    /* 最近事件的状态码：connect.status / enc_change.status / disconnect.reason / passkey action */   /* 本次连接是否收到过 PASSKEY_ACTION */
static int s_pairing_show = 0;
static uint16_t s_sec_conn = BLE_HS_CONN_HANDLE_NONE;  /* 待发起安全请求的连接 */
static uint32_t s_last_hb = 0;

/* ---------------- 多连接：一条 App + 一条 HID 主机，最多 3 条 ---------------- */
#define MAX_CONNS 3

typedef struct {
    int      used;
    uint16_t handle;
    int      is_app;      /* 订阅了 fe62 或发过 AUTH —— 这是 App 那条 */
    int      enc;         /* 链路已加密 = 系统蓝牙配对成功 */
    int      hid_sub;     /* 本连接订阅了 HID 报告（系统 HID 主机那条） */
    uint32_t at;          /* 建立连接的时刻（ms） */
} bconn_t;

static bconn_t s_conns[MAX_CONNS];
static uint16_t s_app_conn = BLE_HS_CONN_HANDLE_NONE;

static bconn_t *conn_find(uint16_t h)
{
    for (int i = 0; i < MAX_CONNS; i++) {
        if (s_conns[i].used && s_conns[i].handle == h) return &s_conns[i];
    }
    return NULL;
}

static bconn_t *conn_alloc(uint16_t h)
{
    for (int i = 0; i < MAX_CONNS; i++) {
        if (!s_conns[i].used) {
            memset(&s_conns[i], 0, sizeof(s_conns[i]));
            s_conns[i].used = 1;
            s_conns[i].handle = h;
            s_conns[i].at = (uint32_t)(esp_timer_get_time() / 1000);
            return &s_conns[i];
        }
    }
    return NULL;
}

static bconn_t *app_conn(void)
{
    if (s_app_conn == BLE_HS_CONN_HANDLE_NONE) return NULL;
    return conn_find(s_app_conn);
}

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
    uint8_t pv = 0;
    if (nvs_get_u8(h, "paired", &pv) == ESP_OK) s_paired = pv ? 1 : 0;
    nvs_close(h);
    s_pin_num = (uint32_t)atoi(s_pin);
    snprintf(s_code, sizeof(s_code), "%s", s_pin);
    ESP_LOGI(TAG, "配对码 %s（已配对=%d）", s_pin, s_paired);
}

/* ---------------- 发送 ---------------- */
static uint16_t s_tx_seq = 0;

/* ATT 单包上限：协商 MTU 512 -> 负载 509 - 协议头 7 = 502 */
#define BLE_MAX_PAYLOAD 490

int ble_send_to(uint16_t conn, uint8_t type, const uint8_t *payload, int len)
{
    if (conn == BLE_HS_CONN_HANDLE_NONE || !s_notify_handle) return -1;
    if (len > BLE_MAX_PAYLOAD) {
        ESP_LOGW(TAG, "负载 %d 超过单包上限 %d，丢弃", len, BLE_MAX_PAYLOAD);
        return -1;
    }
    uint8_t buf[PROTO_HDR_LEN + PROTO_MAX_PAYLOAD];
    int n = proto_encode(type, payload, len, s_tx_seq++, buf, sizeof(buf));
    if (n < 0) return -1;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(buf, (uint16_t)n);
    if (!om) return -1;
    int rc = ble_gatts_notify_custom(conn, s_notify_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "notify conn=%u 失败 rc=%d", conn, rc);
        return -1;
    }
    return n;
}

int ble_send(uint8_t type, const uint8_t *payload, int len)
{
    if (s_app_conn == BLE_HS_CONN_HANDLE_NONE) return -1;
    return ble_send_to(s_app_conn, type, payload, len);
}

/* ---------------- GATT 访问回调 ---------------- */
static int gatt_write_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)attr_handle; (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return 0;

    bconn_t *c = conn_find(conn_handle);
    if (!c) {
        ESP_LOGW(TAG, "RX 来自未知连接 %u，忽略", conn_handle);
        return 0;
    }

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
    ESP_LOGI(TAG, "RX conn=%u type=0x%02X len=%d", conn_handle, pkt.type, (int)pkt.len);

    if (pkt.type == PKG_PING) {
        ble_on_packet(&pkt);
        return 0;
    }
    if (!c->enc) {
        ESP_LOGW(TAG, "未加密（conn=%u，还没系统蓝牙配对），丢弃 type=0x%02X", conn_handle, pkt.type);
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
    static const ble_uuid16_t uuids16[1] = { BLE_UUID16_INIT(0x1812) };
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    /* 规范：DISC_GEN 与 DISC_LTD 不能同时置位；C3 是纯 BLE 芯片必须带 BREDR_UNSUP，
     * 否则部分安卓机把它当双模设备 -> 系统设置里配对异常/超时 */
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    /* 差分实验（2026-12-19）：广播里**不放** HID UUID(0x1812) 与 appearance——
     * 手机上带 0x1812/appearance 时系统设置会把它当 HID 输入设备走 HID 档案配对，
     * 先排除这条路径。HID 服务本身仍注册在 GATT 表里（遥控器功能不受影响）。 */
    (void)uuids16;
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
    if (rc != 0 && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "adv_start rc=%d", rc);
    else ESP_LOGI(TAG, "adv_start rc=%d (0=刚启动 6=EALREADY)", rc);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    s_ev_last = (int)event->type;
    s_ev_count++;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:        s_ev_stat = event->connect.status; break;
    case BLE_GAP_EVENT_DISCONNECT:     s_ev_stat = event->disconnect.reason; break;
    case BLE_GAP_EVENT_ENC_CHANGE:     s_ev_stat = event->enc_change.status; break;
    case BLE_GAP_EVENT_PASSKEY_ACTION: s_ev_stat = event->passkey.params.action; break;
    default:                           s_ev_stat = -1; break;
    }
    ESP_LOGI(TAG, "GAP event=%d (第 %d 个)", event->type, s_ev_count);
    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                uint16_t h = event->connect.conn_handle;
                bconn_t *c = conn_alloc(h);
                if (!c) {
                    ESP_LOGW(TAG, "连接 %u 超过上限 %d，断开", h, MAX_CONNS);
                    ble_gap_terminate(h, 0x13);
                    return 0;
                }
                ESP_LOGI(TAG, "已连接 conn=%u（当前 %d 条）", h,
                         (int)(s_conns[0].used + s_conns[1].used + s_conns[2].used));
                start_adv();   /* 连接期间继续广播：随时可见，别等断开才回来 */
                s_sec_conn = h;   /* 安全请求放到 ble_tick 里发（不在 GAP 回调里调 NimBLE API） */
            } else {
                ESP_LOGW(TAG, "连接失败 status=%d", event->connect.status);
                start_adv();
            }
            return 0;
        case BLE_GAP_EVENT_DISCONNECT: {
            uint16_t h = event->disconnect.conn.conn_handle;
            bconn_t *c = conn_find(h);
            if (c) {
                ESP_LOGI(TAG, "已断开 conn=%u reason=0x%02X is_app=%d authed=%d hid=%d",
                         h, event->disconnect.reason, c->is_app, c->enc, c->hid_sub);
                if (s_app_conn == h) s_app_conn = BLE_HS_CONN_HANDLE_NONE;
                memset(c, 0, sizeof(*c));
            } else {
                ESP_LOGI(TAG, "已断开 conn=%u（未知）", h);
            }
            hid_on_disconnect(h);
            if (!s_paired) s_pairing_show = 1;
            s_numcmp = 0;
            snprintf(s_code, sizeof(s_code), "%s", s_pin);
            start_adv();
            return 0;
        }
        case BLE_GAP_EVENT_SUBSCRIBE: {
            uint16_t h = event->subscribe.conn_handle;
            uint16_t ah = event->subscribe.attr_handle;
            bconn_t *c = conn_find(h);
            ESP_LOGI(TAG, "订阅 conn=%u attr=%u cur_notify=%d", h, ah, event->subscribe.cur_notify);
            if (c && ah == s_notify_handle) {
                c->is_app = 1;
                s_app_conn = h;
                ESP_LOGI(TAG, "App(conn=%u) 订阅了通知", h);
                send_hello();
                if (c->enc) {
                    /* 先加密后订阅（重连常见顺序）：补发“就绪”信号 */
                    uint8_t r = 0;
                    ble_send_to(h, PKG_AUTH_RESULT, &r, 1);
                }
            } else if (hid_on_subscribe(h, ah)) {
                if (c) c->hid_sub = 1;
                ESP_LOGI(TAG, "conn=%u 订阅了 HID 报告", h);
            }
            return 0;
        }
        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(TAG, "MTU conn=%u value=%d", event->mtu.conn_handle, event->mtu.value);
            return 0;
        case BLE_GAP_EVENT_PASSKEY_ACTION: {
            uint16_t h = event->passkey.conn_handle;
            uint8_t act = event->passkey.params.action;
            ESP_LOGI(TAG, "PASSKEY_ACTION conn=%u action=%d", h, act);
            struct ble_sm_io io;
            memset(&io, 0, sizeof(io));
            int rc;
            if (act == BLE_SM_IOACT_DISP) {
                io.action = BLE_SM_IOACT_DISP;
                io.passkey = s_pin_num;
                rc = ble_sm_inject_io(h, &io);
                s_pairing_show = 1;
                s_passkey_seen = 1;
                s_numcmp = 0;
                snprintf(s_code, sizeof(s_code), "%s", s_pin);
                ESP_LOGI(TAG, "Passkey Entry：请在手机系统配对框里输入屏上的配对码 %s（inject rc=%d）", s_code, rc);
            } else if (act == BLE_SM_IOACT_NUMCMP) {
                /* Numeric Comparison：协议栈给的 numcmp 就是要显示给用户核对的那个数。
                 * 之前这里盲目 accept、屏上还是固定码 -> 手机弹窗数字与屏上对不上 -> 配对超时失败。 */
                uint32_t nc = event->passkey.params.numcmp;
                snprintf(s_code, sizeof(s_code), "%06u", (unsigned)(nc % 1000000u));
                io.action = BLE_SM_IOACT_NUMCMP;
                io.numcmp_accept = 1;
                rc = ble_sm_inject_io(h, &io);
                s_pairing_show = 1;
                s_passkey_seen = 1;
                s_numcmp = 1;
                ESP_LOGI(TAG, "Numeric Comparison：屏上显示 %s，请核对手机弹窗数字一致后点确认（inject rc=%d）", s_code, rc);
            } else {
                io.action = act;
                rc = ble_sm_inject_io(h, &io);
                s_passkey_seen = 1;
                ESP_LOGW(TAG, "未知 passkey action=%d（inject rc=%d）", act, rc);
            }
            return 0;
        }
        case BLE_GAP_EVENT_ENC_CHANGE: {
            uint16_t h = event->enc_change.conn_handle;
            int st = event->enc_change.status;
            bconn_t *c = conn_find(h);
            ESP_LOGI(TAG, "ENC_CHANGE conn=%u status=%d", h, st);
            if (st == 0) {
                if (c) c->enc = 1;
                s_pairing_show = 0;
                if (!s_paired) {
                    s_paired = 1;
                    nvs_handle_t nh;
                    if (nvs_open("ebadge", NVS_READWRITE, &nh) == ESP_OK) {
                        nvs_set_u8(nh, "paired", 1);
                        nvs_commit(nh);
                        nvs_close(nh);
                    }
                    ESP_LOGI(TAG, "首次配对成功（已持久化）");
                } else {
                    ESP_LOGI(TAG, "配对成功（已配对过，链路加密）");
                }
                if (c && c->is_app) {
                    uint8_t r = 0;
                    ble_send_to(h, PKG_AUTH_RESULT, &r, 1);
                }
            } else {
                ESP_LOGW(TAG, "配对失败/取消 status=%d (%s)", st, sm_err_str(st));
                if (!s_paired) s_pairing_show = 1;
                if (!s_paired && !s_justworks) {
                    /* 一次降级机会：手机不接受我们的 MITM/passkey 方案 -> 改 Just Works 再试一次 */
                    s_justworks = 1;
                    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
                    ble_hs_cfg.sm_mitm = 0;
                    ESP_LOGW(TAG, "降级 Just Works（io_cap=NO_IO, mitm=0），删旧绑定等手机重连重试");
                    struct ble_gap_conn_desc d2;
                    if (ble_gap_conn_find(h, &d2) == 0) {
                        ble_store_util_delete_peer(&d2.peer_id_addr);
                    }
                    s_pairing_show = 0;
                    start_adv();
                }
            }
            return 0;
        }
        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            struct ble_gap_conn_desc desc;
            int rc = ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc);
            if (rc == 0) {
                ble_store_util_delete_peer(&desc.peer_id_addr);
                ESP_LOGW(TAG, "REPEAT_PAIRING：删旧绑定重试");
            }
            return BLE_GAP_REPEAT_PAIRING_RETRY;
        }
        case BLE_GAP_EVENT_ADV_COMPLETE:
            ESP_LOGI(TAG, "ADV_COMPLETE reason=%d，重开广播", event->adv_complete.reason);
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
    /* 首选 MTU 拉大：App 请求 512 时直接接受 */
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
    ESP_LOGI(TAG, "GATT 就绪，开始广播");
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
    s_pairing_show = s_paired ? 0 : 1;

    esp_log_level_set("NimBLE", ESP_LOG_DEBUG);   /* 只让 NimBLE 打 debug，其余 INFO */
    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_hs_cfg.reset_cb = NULL;
    /* 链路加密：Just Works 绑定（SC）；应用层再用 6 位码确认"谁能操作" */
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;   /* 设备屏显示配对码，手机系统弹框输码 */
    /* 官方 bleprph 示例：ENC | ID（ID/IRK 必须一起分配，否则部分安卓机型配对会失败） */
    ble_hs_cfg.sm_our_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;

    ble_svc_gap_device_name_set("E-Badge");
    nimble_port_freertos_init(ble_host_task);
}

/* ---------------- 对外状态 ---------------- */
int ble_connected(void)
{
    for (int i = 0; i < MAX_CONNS; i++) if (s_conns[i].used) return 1;
    return 0;
}

int ble_show_pairing(void)
{
    return (!s_paired) || s_pairing_show;
}

const char *ble_pin(void) { return s_code; }

int ble_dbg_last_ev(void) { return s_ev_last; }
int ble_dbg_ev_count(void) { return s_ev_count; }
int ble_dbg_ev_stat(void) { return s_ev_stat; }
int ble_dbg_sec_rc(void) { return s_sec_rc; }

int ble_pair_numcmp(void) { return s_numcmp; }

void ble_tick(uint32_t now_ms)
{
    if (s_sec_conn != BLE_HS_CONN_HANDLE_NONE) {
        uint16_t h = s_sec_conn;
        s_sec_conn = BLE_HS_CONN_HANDLE_NONE;
        if (conn_find(h)) {
            int rc = ble_gap_security_initiate(h);
            s_sec_rc = rc;
            ESP_LOGI(TAG, "security_initiate conn=%u rc=%d", h, rc);
        }
    }
    /* 超时清理：App 连接连上但 60 秒不认证 → 踢掉；不明连接（既不是 App 也没订 HID）120 秒踢掉 */
    for (int i = 0; i < MAX_CONNS; i++) {
        bconn_t *c = &s_conns[i];
        if (!c->used) continue;
        if (!c->enc && now_ms - c->at > 120000) {
            ESP_LOGW(TAG, "conn=%u 120s 内没完成配对（未加密），断开", c->handle);
            ble_gap_terminate(c->handle, 0x13);
        }
    }

    bconn_t *ac = app_conn();
    if (!ac || !ac->enc) return;
    if (now_ms - s_last_hb < 5000) return;
    s_last_hb = now_ms;
    uint8_t hb[3] = { 87, 200, 0 };
    ble_send(PKG_HEARTBEAT, hb, 3);
    ble_send_state();
}
