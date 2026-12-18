#include "hid.h"

#include "esp_log.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"

#include <string.h>

static const char *TAG = "hid";

static const ble_uuid16_t UUID_HID_INFO   = BLE_UUID16_INIT(0x2A4A);
static const ble_uuid16_t UUID_HID_RPTMAP = BLE_UUID16_INIT(0x2A4B);
static const ble_uuid16_t UUID_HID_RPT    = BLE_UUID16_INIT(0x2A4D);
static const ble_uuid16_t UUID_HID_SVC    = BLE_UUID16_INIT(0x1812);

/* 报告描述符：Consumer Control 页，5 个用法 */
static uint8_t HID_REPORT_MAP[] = {
    0x05, 0x0C,        /* Usage Page (Consumer)          */
    0x09, 0xE9,        /* Usage (Volume Increment)       */
    0x09, 0xEA,        /* Usage (Volume Decrement)       */
    0x09, 0xB5,        /* Usage (AC Next)                */
    0x09, 0xB6,        /* Usage (AC Previous)            */
    0x09, 0x1B,        /* Usage (Camera)                 */
    0xA1, 0x02,        /* Collection (Application)       */
    0x85, 0x01,        /*   Report ID (1)                */
    0x75, 0x10,        /*   Report Size (16)             */
    0x95, 0x01,        /*   Report Count (1)             */
    0x15, 0x00,        /*   Logical Minimum (0)          */
    0x26, 0xFF, 0x00,  /*   Logical Maximum (255)        */
    0x19, 0x01,        /*   Usage Minimum (1)            */
    0x29, 0x05,        /*   Usage Maximum (5)            */
    0x81, 0x02,        /*   Input (Data,Var,Abs)         */
    0xC0               /* End Collection                */
};

static const uint16_t HID_USAGE[HID_KEY_COUNT] = { 0xE9, 0xEA, 0xB5, 0xB6, 0x1B };

static uint16_t s_report_handle = 0;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static int      s_subscribed = 0;

int hid_ready(void)
{
    return s_subscribed;
}

void hid_on_connect(uint16_t conn_handle)
{
    s_conn_handle = conn_handle;
    s_subscribed = 0;
}

void hid_on_disconnect(void)
{
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_subscribed = 0;
}

void hid_on_subscribe(uint16_t attr_handle)
{
    s_report_handle = attr_handle;
    s_subscribed = 1;
    ESP_LOGI(TAG, "App 已订阅 HID 报告 handle=%d", attr_handle);
}

int hid_send_key(hid_key_t key)
{
    if (!s_subscribed || key >= HID_KEY_COUNT) return -1;
    uint8_t report[2] = { 0x01, 0x00 };
    report[1] = (uint8_t)(HID_USAGE[key] & 0xFF);

    struct os_mbuf *om = ble_hs_mbuf_from_flat(report, sizeof(report));
    if (!om) return -1;
    int rc = ble_gatts_notify_custom(s_conn_handle, s_report_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "HID 报告发送失败 rc=%d", rc);
        return -1;
    }
    ESP_LOGI(TAG, "已发送 HID 键 usage=0x%02X", report[1]);
    return 0;
}

/* ---------------- GATT 服务定义 ---------------- */
static int hid_read_info(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    static const uint8_t info[2] = { 0x01, 0x01 };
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
    (void)conn_handle; (void)attr_handle; (void)ctxt; (void)arg;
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
                .val = { .len = 0 },
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &UUID_HID_RPTMAP.u,
                .access_cb = hid_read_map,
                .val = { .len = 0 },
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &UUID_HID_RPT.u,
                .access_cb = hid_report_cb,
                .val = { .len = 0 },
                .flags = BLE_GATT_CHR_F_NOTIFY,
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
