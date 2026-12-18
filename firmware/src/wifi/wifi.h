/* Wi-Fi 兜底：手机不在 / 蓝牙没连上时，设备自己联网取天气 + NTP 对时
 *
 * 语义（2026-12-17 拍板）：
 *   有 BLE  -> 数据由 App 推，设备不联网
 *   无 BLE  -> 设备自己连 Wi-Fi，取 Open-Meteo 天气 + NTP 时钟
 *
 * 天气接口：Open-Meteo（免费免 Key），URL 固件内置；
 * 经纬度由 App 配网时下发，存 NVS。
 */
#ifndef WIFI_H
#define WIFI_H

#include <stdint.h>

void wifi_init(void);
/* 配网参数更新后调用：重读 NVS 并立刻生效 */
void wifi_apply(void);
/* 由主循环周期调用 */
void wifi_tick(uint32_t now_ms);
/* 设备当前拿到的天气是不是"陈旧"的（超 TTL） */
int  wifi_weather_stale(void);

#endif /* WIFI_H */
