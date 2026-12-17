# UI 素材（你放，我转）

固件端 240x240 RGB565 圆屏的**全部图标与图形素材**。
每个目录下的 README.md 列着**确切的文件名、尺寸、用途**（由脚本生成，别手改）。

## 规则（照做就不返工）

| 项 | 规定 |
|---|---|
| 格式 | **PNG**（源文件用 SVG 最省事，**只入库 PNG**） |
| 色彩 | **彩色 RGBA，保留抗锯齿边缘**（固件端主视觉全部彩色） |
| 背景 | **透明**（alpha 通道干净，别留半透明杂边） |
| 例外 | 仅 `assets/icons/ui/` 的 16x16 小件用**纯白单色**（要贴任意背景） |
| 风格 | 描边风，2px 描边（32x32）/ 1px（16x16）；圆头端点；四周留 1px |
| 尺寸 | **不得改动**（固件按名字与尺寸引用） |
| 命名 | 见各目录 README，**照抄文件名** |

## 目录

    assets/icons/weather/   16 个天气图标 32x32（与 WMO 码一一对应）
    assets/icons/card/      11 个卡片图标 32x32（菜单项 + App 宫格同源）
    assets/icons/key/        4 个遥控器键位图标 24x24
    assets/icons/ui/         4 个 UI 小件 16x16（单色）
    assets/bitmaps/          木鱼图形 96x96
    assets/app/              App 图标 1024 / 启动页 / 空态插画
    assets/app/cards/       11 张卡片彩色缩略 240x240

## 放完怎么验

    python3 firmware/tools/check_assets.py

输出缺哪些、哪些尺寸不对。**文件放对位置、同尺寸即可**，转换（PNG → RGB565+alpha 数组、
反显补偿、CI 校验、预览拼版）由我来做。

## 命名对应的 WMO 码 / 卡 ID

天气：见 `assets/icons/weather/README.md`。
卡片：`card_gallery`(0) `card_clock`(1) `card_weather`(2) `card_qr`(3)
`card_woodfish`(4) `card_wheel`(5) `card_lamp`(6) `card_remote`(7)
`card_notify`(8) `card_timer`(9) `card_calendar`(10)。

## 规范出处

- 风格与流程：《docs/10-UI素材规范.md》
- 逐张清单与用法：《docs/11-图标清单.md》
