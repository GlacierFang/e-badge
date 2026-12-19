/* BLE GATT 服务（服务端）
 *
 * 服务 0000fe60-0000-1000-8000-00805f9b34fb
 *   写特征 0000fe61-...  App -> 设备（指令 / 图片分包）
 *   通知特征 0000fe62-... 设备 -> App（状态 / 心跳 / 按键事件）
 *
 * 认证：**应用层 PIN**（不是链路层 PIN）。
 *   设备开机生成 6 位码并**显示在屏上**，用户在 App 里输入 -> AUTH 包校验 -> 本连接视为已认证。
 *   未认证时只放行 PING / AUTH，其余写操作一律丢弃。
 */
#ifndef BLE_H
#define BLE_H

#include <stdint.h>
#include "ble/proto.h"

void ble_init(void);
int  ble_connected(void);
int  ble_show_pairing(void);
const char *ble_pin(void);
/* 当前配对码页显示的数字（Passkey Entry=固定码；Numeric Comparison=协议栈给的 numcmp） */
int  ble_pair_numcmp(void);
/* 调试：最近 GAP 事件号 / 事件总数（配对页上显示） */
int  ble_dbg_last_ev(void);
int  ble_dbg_ev_count(void);
int  ble_dbg_ev_stat(void);
int  ble_dbg_sec_rc(void);

/* 发一个包给 App（已认证的那条连接 / 最近发 AUTH 的那条） */
int ble_send(uint8_t type, const uint8_t *payload, int len);
/* 发到指定连接（内部用：未认证拒绝、hello 等） */
int ble_send_to(uint16_t conn, uint8_t type, const uint8_t *payload, int len);

/* 周期任务：心跳等 */
void ble_tick(uint32_t now_ms);

/* 收到 App 的包 -> 交给应用处理（在 BLE 任务里调用） */
void ble_on_packet(const proto_pkt_t *pkt);
/* 状态快照（App 显示真实数据用） */
void ble_send_state(void);
/* 当前显示的卡片（状态快照里带） */
void ble_set_current_card(int card_id);
int  ble_current_card(void);

#endif /* BLE_H */
