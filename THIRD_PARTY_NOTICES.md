# 第三方素材与许可

本项目固件与 App 使用了以下第三方资源。

## GNU Unifont

- **用途**：16x16 汉字点阵（固件内置子集，firmware/src/res/font_cjk16.h）
- **来源**：GNU Unifont 15.1.05
  - https://unifoundry.com/unifont/
  - 构建文件：unifont-15.1.05.hex（sha256 bebdcabd07a26e1b7162c58c1dc5f43a4c65a303bbcd2a45e3ba41f5ff5f7124）
- **许可**：GNU GPL v2，**并带字体例外条款**（Font Exception）——
  允许把字形数据作为独立作品与本项目一同分发。
- **本仓只收录实际用到的 131 个字**（4.7KB），其余未收录。
- **附带义务**：分发时须保留 GPL 与例外条款的说明，本文件即为该说明的落点。
- **生成方式**：python3 firmware/tools/gen_cjk_font.py（源文件自动下载 + sha256 钉死校验）

## 屏厂参考例程（ASCII 点阵）

- **用途**：ASCII 四档点阵（6x12 / 8x16 / 12x24 / 16x32），firmware/src/gfx/fonts.h
- **来源**：docs/参考文档/lcdfont.h（随屏厂例程一同分发）
- **处理**：只抽取 ASCII 部分；汉字不取（汉字走 Unifont 子集 / App 下发字模）

## 本项目自有素材

- 天气图标、状态图标、木鱼图形、App 图标与卡片缩略：自绘，版权归本项目。

## TJpgDec (ChaN)

- **用途**：JPG 流式解码（固件端图库把 LittleFS 里的 JPG 解到帧缓冲）
- **来源**：https://github.com/RT-Thread-packages/TJpgDec （vendor 在 firmware/src/gfx/tjdec/）
  - 原始作者：ChaN（TJpgDec, BSD 3-Clause）
  - 许可证文件：firmware/src/gfx/tjdec/LICENSE
- **修改**：把 RT-Thread 的 rtthread.h 换成 tjpgd_config.h（输出 RGB565、输入缓冲 512B、1:1）。
- 输出是**原生小端 RGB565**，与固件帧缓冲一致，**不需要换字节序**。

## zhdate（农历表）

- **用途**：固件的农历换算（1900..2100 年份码表 + 春节日期表）
- **来源**：https://pypi.org/project/zhdate/ （MIT）—— 工作区 vendor/zhdate
- **处理**：只抽取数据表 vendor 到 firmware/tools/lunar_data.txt，由 firmware/tools/gen_lunar.py
  转成 C 数组（firmware/src/cal/lunar_table.h）；**固件不依赖 Python 库**。
- **校验**：固件的换算结果由 firmware/tools/check_cal.py 与 zhdate 逐日对照（2020..2030 零差异）。

