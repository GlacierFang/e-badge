#include "hid.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_att.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"

#include <string.h>

static const char *TAG = "hid";

static const ble_uuid16_t UUID_HID_INFO   = BLE_UUID16_INIT(0x2A4A);
static const ble_uuid16_t UUID_HID_RPTMAP = BLE_UUID16_INIT(0x2A4B);
static const ble_uuid16_t UUID_HID_RPT    = BLE_UUID16_INIT(0x2A4D);
static const ble_uuid16_t UUID_HID_SVC    = BLE_UUID16_INIT(0x1812);
static const ble_uuid16_t UUID_HID_CTRL   = BLE_UUID16_INIT(0x2A4C);   /* HID Control Point (HOGP 必选) */
static const ble_uuid16_t UUID_HID_RPTREF = BLE_UUID16_INIT(0x2908);   /* Report Reference 描述符 */

/* 报告描述符：Consumer Control 页，5 个用法 */
static uint8_t HID_REPORT_MAP[] = {
    0x05, 0x0C,        /* Usage Page (Consumer)                     */
    0x09, 0x01,        /* Usage (Consumer Control)                  */
    0xA1, 0x01,        /* Collection (Application)                  */
    0x85, 0x01,        /*   Report ID (1)                           */
    0x19, 0x01,        /*   Usage Minimum (0x0001)                  */
    0x2A, 0xBC, 0x02,  /*   Usage Maximum (0x02BC)                  */
    0x15, 0x00,        /*   Logical Minimum (0)                     */
    0x26, 0xBC, 0x02,  /*   Logical Maximum (0x02BC)                */
    0x75, 0x10,        /*   Report Size (16)                        */
    0x95, 0x01,        /*   Report Count (1)                        */
    0x81, 0x00,        /*   Input (Data, Array, Abs)                */
    0xC0               /* End Collection                            */
};

static const uint16_t HID_USAGE[HID_KEY_COUNT] = { 0xE9, 0xEA, 0xB5, 0xB6, 0x1B };

static uint16_t s_report_handle = 0;
static uint8_t  s_last_report[3] = { 0x01, 0x00, 0x00 };   /* 读 Report 时返回最近一次的值 */
static uint16_t s_hid_conn = BLE_HS_CONN_HANDLE_NONE;   /* 系统 HID 主机那条连接 */
static int      s_subscribed = 0;
static uint32_t s_release_at = 0;

int hid_ready(void)
{
    return s_subscribed;
}

void hid_on_disconnect(uint16_t conn_handle)
{
    if (conn_handle == s_hid_conn || conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        s_hid_conn = BLE_HS_CONN_HANDLE_NONE;
        s_subscribed = 0;
    }
}

int hid_on_subscribe(uint16_t conn_handle, uint16_t attr_handle)
{
    if (attr_handle != s_report_handle) return 0;   /* 不是 HID 报告，忽略 */
    s_hid_conn = conn_handle;
    s_subscribed = 1;
    ESP_LOGI(TAG, "conn=%u 订阅了 HID 报告", conn_handle);
    return 1;
}

static int send_report(uint16_t usage)
{
    uint8_t report[3] = { 0x01, (uint8_t)(usage & 0xFF), (uint8_t)(usage >> 8) };
    memcpy(s_last_report, report, sizeof(report));
    struct os_mbuf *om = ble_hs_mbuf_from_flat(report, sizeof(report));
    if (!om) return -1;
    if (s_hid_conn == BLE_HS_CONN_HANDLE_NONE) return -1;
    int rc = ble_gatts_notify_custom(s_hid_conn, s_report_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "HID 报告发送失败 rc=%d", rc);
        return -1;
    }
    return 0;
}

int hid_send_key(hid_key_t key)
{
    if (!s_subscribed || key >= HID_KEY_COUNT) return -1;
    if (send_report(HID_USAGE[key]) != 0) return -1;
    /* 松开报告必须补发，否则主机会认为键一直按着 */
    s_release_at = (uint32_t)(esp_timer_get_time() / 1000) + 40;
    if (s_release_at == 0) s_release_at = 1;
    ESP_LOGI(TAG, "已发送 HID 键 usage=0x%02X", HID_USAGE[key]);
    return 0;
}

/* 主循环里调用：到点补发松开报告 */
void hid_tick(uint32_t now_ms)
{
    if (!s_release_at) return;
    if ((int32_t)(now_ms - s_release_at) < 0) return;
    s_release_at = 0;
    if (s_subscribed) send_report(0);
}

/* ---------------- GATT 服务定义 ---------------- */
static int hid_read_info(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    /* bcdHID=1.11, bCountryCode=0, Flags=0x02 (NormallyConnectable) */
    static const uint8_t info[4] = { 0x11, 0x01, 0x00, 0x02 };
    os_mbuf_append(ctxt->om, info, sizeof(info));
    return 0;
}

static int hid_read_map(uint16_t conn_handle, uint16_t attr_handle,
                        struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    os_mbuf_append(ctxt->om, HID_REPORT_MAP, sizeof(HID_REPORT_MAP));
    return 0;
}

static int hid_report_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        os_mbuf_append(ctxt->om, s_last_report, sizeof(s_last_report));
    }
    return 0;
}

static int hid_ctrl_cb(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)ctxt; (void)arg;
    return 0;
}

/* Report Reference: Report ID=1, Report Type=1 (Input) */
static int hid_rptref_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    static const uint8_t ref[2] = { 0x01, 0x01 };
    os_mbuf_append(ctxt->om, ref, sizeof(ref));
    return 0;
}

static const struct ble_gatt_svc_def HID_SVCS[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_HID_SVC.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &UUID_HID_INFO.u,
                .access_cb = hid_read_info,

                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &UUID_HID_RPTMAP.u,
                .access_cb = hid_read_map,
                /* HOGP：Report Map 要加密读 -> 系统连上后读它会自己触发配对/加密 */
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC,
            },
            {
                .uuid = &UUID_HID_CTRL.u,
                .access_cb = hid_ctrl_cb,
                .flags = BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &UUID_HID_RPT.u,
                .access_cb = hid_report_cb,
                .val_handle = &s_report_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_NOTIFY,
                .descriptors = (struct ble_gatt_dsc_def[]) {
                    {
                        .uuid = &UUID_HID_RPTREF.u,
                        .att_flags = BLE_ATT_F_READ,
                        .access_cb = hid_rptref_cb,
                    },
                    { 0 },
                },
            },
            { 0 },
        },
    },
    { 0 },
};

const struct ble_gatt_svc_def *hid_services(void)
{
    return HID_SVCS;
}

void hid_init(void)
{
}
