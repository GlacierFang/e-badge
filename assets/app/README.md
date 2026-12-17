# App 端素材（彩色，不限 1bpp）

固件端素材：**彩色 RGBA + 透明底**（保留抗锯齿边缘）；仅 UI 小件为单色 1bpp。App 端为彩色。
文件名与尺寸**不得改动**（固件按名字与尺寸引用）。

| 文件 | 尺寸 | 用途 | 状态 |
|---|---|---|---|
| `app_icon.png` | 1024x1024 | App 图标：圆底 + 琥珀圆屏缩略 | 缺 |
| `app_splash.png` | 750x1334 | App 启动页，与图标同源 | 缺 |
| `empty_device.png` | 640x360 | 空态插画（未连接设备时） | 缺 |

本目录由 `firmware/tools/check_assets.py --write-readme` 生成，请勿手改。
