# 卡片图标（彩色 RGBA，48x48）—— 固件菜单与 App 宫格共用，1:1 不放大

固件端素材：**彩色 RGBA + 透明底**（保留抗锯齿边缘）；仅 UI 小件为单色 1bpp。App 端为彩色。
文件名与尺寸**不得改动**（固件按名字与尺寸引用）。

| 文件 | 尺寸 | 用途 | 状态 |
|---|---|---|---|
| `card_gallery.png` | 48x48 | 图库（相框/山与太阳）—— 卡 ID 0 | 缺 |
| `card_clock.png` | 48x48 | 圆形时钟 —— 卡 ID 1 | 缺 |
| `card_weather.png` | 48x48 | 天气与日昼月相 —— 卡 ID 2 | 缺 |
| `card_qr.png` | 48x48 | 微信二维码名片 —— 卡 ID 3 | 缺 |
| `card_woodfish.png` | 48x48 | 电子木鱼 —— 卡 ID 4 | 缺 |
| `card_wheel.png` | 48x48 | 动态转盘 —— 卡 ID 5 | 缺 |
| `card_lamp.png` | 48x48 | 氛围灯/应援灯牌 —— 卡 ID 6 | 缺 |
| `card_remote.png` | 48x48 | BLE HID 遥控器 —— 卡 ID 7 | 缺 |
| `card_notify.png` | 48x48 | 通知/歌词副屏 —— 卡 ID 8 | 缺 |
| `card_timer.png` | 48x48 | 倒计时/番茄钟 —— 卡 ID 9（P1） | 缺 |
| `card_calendar.png` | 48x48 | 日历/农历/节气 —— 卡 ID 10（P1） | 缺 |

本目录由 `firmware/tools/check_assets.py --write-readme` 生成，请勿手改。
