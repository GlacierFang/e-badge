/* BLE HID over GATT（HOGP）—— 把徽章当"遥控器"，按键映射到手机
 *
 * 服务 0x1812 (Human Interface Device)：
 *   0x2A4A HID Information（读）
 *   0x2A4B Report Map（读，报告描述符）
 *   0x2A4D Report（notify，按键报告）
 *
 * 报告用 Consumer Control 页（0x0C），Android 映射为媒体键：
 *   音量+ (0xE9) / 音量- (0xEA) / 下一曲 (0xB5) / 上一曲 (0xB6) / 相机 (0x1B)
 */
#ifndef HID_H
#define HID_H

#include <stdint.h>
#include "host/ble_gatt.h"

typedef enum {
    HID_KEY_VOL_UP = 0,
    HID_KEY_VOL_DOWN,
    HID_KEY_NEXT,
    HID_KEY_PREV,
    HID_KEY_CAMERA,
    HID_KEY_COUNT,
} hid_key_t;

void hid_init(void);
int  hid_send_key(hid_key_t key);
int  hid_ready(void);
/* 主循环里调用：定时补发松开报告 */
void hid_tick(uint32_t now_ms);
void hid_on_disconnect(uint16_t conn_handle);
/* 返回 1 表示这个 attr 是 HID 报告（已记录该连接为 HID 主机） */
int  hid_on_subscribe(uint16_t conn_handle, uint16_t attr_handle);
const struct ble_gatt_svc_def *hid_services(void);

#endif /* HID_H */
