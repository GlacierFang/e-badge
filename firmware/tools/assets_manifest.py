#!/usr/bin/env python3
"""素材清单（唯一真相源）：每个图标的文件名、尺寸、用途、色彩模式。

被 check_assets.py 用来：
  - 生成各目录的 README.md（--write-readme）
  - 校验 assets/ 下文件是否齐全、尺寸是否对（--check）
"""
import os

# (类目录, 文件名, 宽, 高, 用途/画什么)
WEATHER = [
    ("clear",         32, 32, "晴（白天）—— WMO 0,1"),
    ("clear_night",   32, 32, "晴（夜间，月牙）—— WMO 0,1 且 is_day=0"),
    ("partly",        32, 32, "局部多云 —— WMO 2"),
    ("overcast",      32, 32, "阴 —— WMO 3（**先出这张定笔法，其余照它派生**）"),
    ("fog",           32, 32, "雾 —— WMO 45,48"),
    ("drizzle",       32, 32, "毛毛雨 —— WMO 51,53,55,56,57"),
    ("rain_light",    32, 32, "小雨 —— WMO 61"),
    ("rain_mid",      32, 32, "中雨 —— WMO 63"),
    ("rain_heavy",    32, 32, "大雨 —— WMO 65"),
    ("freezing",      32, 32, "冻雨 —— WMO 66,67"),
    ("snow_light",    32, 32, "小雪 —— WMO 71,77"),
    ("snow_mid",      32, 32, "中雪 —— WMO 73"),
    ("snow_heavy",    32, 32, "大雪 —— WMO 75,86"),
    ("showers",       32, 32, "阵雨 —— WMO 80,81,82"),
    ("snow_showers",  32, 32, "阵雪 —— WMO 85"),
    ("thunder",       32, 32, "雷暴 —— WMO 95,96,99"),
]

CARD = [
    ("card_gallery",    32, 32, "图库（相框/山与太阳）—— 卡 ID 0"),
    ("card_clock",      32, 32, "圆形时钟 —— 卡 ID 1"),
    ("card_weather",    32, 32, "天气与日昼月相 —— 卡 ID 2"),
    ("card_qr",         32, 32, "微信二维码名片 —— 卡 ID 3"),
    ("card_woodfish",   32, 32, "电子木鱼 —— 卡 ID 4"),
    ("card_wheel",      32, 32, "动态转盘 —— 卡 ID 5"),
    ("card_lamp",       32, 32, "氛围灯/应援灯牌 —— 卡 ID 6"),
    ("card_remote",     32, 32, "BLE HID 遥控器 —— 卡 ID 7"),
    ("card_notify",     32, 32, "通知/歌词副屏 —— 卡 ID 8"),
    ("card_timer",      32, 32, "倒计时/番茄钟 —— 卡 ID 9（P1）"),
    ("card_calendar",   32, 32, "日历/农历/节气 —— 卡 ID 10（P1）"),
]

KEY = [
    ("key_camera",    24, 24, "相机快门 —— 遥控器卡：拍照"),
    ("key_page",      24, 24, "翻页 —— 遥控器卡：上一张/下一张"),
    ("key_vol_up",    24, 24, "喇叭+加号 —— 遥控器卡：音量+"),
    ("key_vol_down",  24, 24, "喇叭+减号 —— 遥控器卡：音量-"),
]

UI = [
    ("ui_cursor",        16, 16, "向下三角 —— 菜单当前项光标"),
    ("ui_arrow_left",    16, 16, "左箭头 —— 菜单横向滚动提示"),
    ("ui_arrow_right",   16, 16, "右箭头 —— 菜单横向滚动提示"),
    ("ui_check",         16, 16, "对勾 —— 倒计时已完成"),
]

BITMAP = [
    ("woodfish", 96, 96, "木鱼图形（剪影）—— 木鱼卡中央；敲击回弹由固件程序缩放，只要这一张"),
]

APP = [
    ("app_icon",     1024, 1024, "App 图标：圆底 + 琥珀圆屏缩略"),
    ("app_splash",    750, 1334, "App 启动页，与图标同源"),
    ("empty_device",  640,  360, "空态插画（未连接设备时）"),
]

APP_CARD = [
    ("thumb_gallery",   240, 240, "图库缩略（卡片彩色缩小版，圆形裁切）"),
    ("thumb_clock",     240, 240, "时钟缩略"),
    ("thumb_weather",   240, 240, "天气月相缩略"),
    ("thumb_qr",        240, 240, "二维码缩略"),
    ("thumb_woodfish",  240, 240, "木鱼缩略"),
    ("thumb_wheel",     240, 240, "转盘缩略"),
    ("thumb_lamp",      240, 240, "氛围灯缩略"),
    ("thumb_remote",    240, 240, "遥控器缩略"),
    ("thumb_notify",    240, 240, "通知歌词缩略"),
    ("thumb_timer",     240, 240, "倒计时缩略"),
    ("thumb_calendar",  240, 240, "日历农历节气缩略"),
]

DIRS = [
    ("assets/icons/weather", WEATHER, "天气图标（彩色 RGBA，32x32）"),
    ("assets/icons/card",    CARD,    "卡片图标（彩色 RGBA，32x32）—— 菜单项与 App 宫格同源"),
    ("assets/icons/key",     KEY,     "遥控器键位图标（彩色 RGBA，24x24）"),
    ("assets/icons/ui",      UI,      "UI 小件（单色 1bpp，16x16）"),
    ("assets/bitmaps",       BITMAP,  "大图素材"),
    ("assets/app",           APP,     "App 端素材（彩色，不限 1bpp）"),
    ("assets/app/cards",     APP_CARD, "App 端卡片缩略（彩色，240x240）"),
]


def all_items():
    for d, items, _ in DIRS:
        for name, w, h, desc in items:
            yield d, name, w, h, desc
