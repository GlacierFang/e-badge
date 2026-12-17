# 固件 —— 电子吧唧 E-Badge

ESP32-C3 SuperMini + GC9A01 1.28" 240x240 圆屏。

## 目录

    src/hal/    板级引脚（board.h）、GC9A01 驱动（gc9a01.c）
    src/gfx/    帧缓冲与绘图图元（圆/弧/文字/位图）—— M1 起
    src/cards/  九张卡片模块 —— M1 起
    src/ble/    GATT 服务与协议编解码 —— M2 起
    src/wifi/   Wi-Fi 兜底（天气 + NTP 对时）—— M4 起
    tools/      资源生成脚本（gen_init.py 等）

## 构建

    cd firmware
    pio run -e esp32-c3          # PlatformIO + ESP-IDF
    pio run -e esp32-c3 -t upload

**本机不装 PlatformIO** —— 固件由 GitHub Actions 编译，产物在 Releases（fw-短SHA）。

## 烧录

C3 原生 USB（USB Serial/JTAG），无需外置 USB-TTL：

    esptool.py --chip esp32c3 -b 460800 write_flash 0x0 merged.bin

## 硬规矩（写在代码里，别忘）

- 反显必开（0x21）；方向位 0x36 屏厂给的是 0x48，**画面左右镜像就改 0x08**。
- 零偏移：col_offset = 0, row_offset = 0。
- RGB565 大端序；SPI MODE0。
- 关键元素半径 <= 105px；二维码落在 36~204；长文本只在 Y=90~150。

## 生成物纪律

    python3 firmware/tools/gen_init.py          # 重新生成 GC9A01 初始化序列
    python3 firmware/tools/gen_init.py --check  # CI 校验（源文件与生成物必须一致）
