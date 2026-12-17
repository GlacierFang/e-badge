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
