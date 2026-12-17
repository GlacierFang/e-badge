# 天气图标（彩色 RGBA，32x32）

固件端素材：**彩色 RGBA + 透明底**（保留抗锯齿边缘）；仅 UI 小件为单色 1bpp。App 端为彩色。
文件名与尺寸**不得改动**（固件按名字与尺寸引用）。

| 文件 | 尺寸 | 用途 | 状态 |
|---|---|---|---|
| `clear.png` | 32x32 | 晴（白天）—— WMO 0,1 | 缺 |
| `clear_night.png` | 32x32 | 晴（夜间，月牙）—— WMO 0,1 且 is_day=0 | 缺 |
| `partly.png` | 32x32 | 局部多云 —— WMO 2 | 缺 |
| `overcast.png` | 32x32 | 阴 —— WMO 3（**先出这张定笔法，其余照它派生**） | 缺 |
| `fog.png` | 32x32 | 雾 —— WMO 45,48 | 缺 |
| `drizzle.png` | 32x32 | 毛毛雨 —— WMO 51,53,55,56,57 | 缺 |
| `rain_light.png` | 32x32 | 小雨 —— WMO 61 | 缺 |
| `rain_mid.png` | 32x32 | 中雨 —— WMO 63 | 缺 |
| `rain_heavy.png` | 32x32 | 大雨 —— WMO 65 | 缺 |
| `freezing.png` | 32x32 | 冻雨 —— WMO 66,67 | 缺 |
| `snow_light.png` | 32x32 | 小雪 —— WMO 71,77 | 缺 |
| `snow_mid.png` | 32x32 | 中雪 —— WMO 73 | 缺 |
| `snow_heavy.png` | 32x32 | 大雪 —— WMO 75,86 | 缺 |
| `showers.png` | 32x32 | 阵雨 —— WMO 80,81,82 | 缺 |
| `snow_showers.png` | 32x32 | 阵雪 —— WMO 85 | 缺 |
| `thunder.png` | 32x32 | 雷暴 —— WMO 95,96,99 | 缺 |

本目录由 `firmware/tools/check_assets.py --write-readme` 生成，请勿手改。
