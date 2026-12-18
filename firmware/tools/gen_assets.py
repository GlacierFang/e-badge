#!/usr/bin/env python3
"""把 assets/ 下的 PNG 素材转成固件用的 C 数组（RGB565 + alpha8）。

输出: firmware/src/res/res_<类别>.h  +  res_images.h（索引表）
用法（在仓库根执行）:
    python3 firmware/tools/gen_assets.py            # 生成
    python3 firmware/tools/gen_assets.py --check    # CI 校验（与入库文件一致）
    python3 firmware/tools/gen_assets.py --preview  # 出预览拼版图

关键约定:
  - **反显补偿**：屏厂初始化序列要求开 0x21（反显），RGB565 屏上等于像素取反
    （我们给的红在屏上会变青）。所以这里把颜色**取反**后再写进数组。
  - **alpha**：8bit，固件侧混合 dst = (src*a + dst*(255-a)) >> 8。
  - 尺寸必须与清单一致（check_assets.py 也在查），这里再查一遍是双保险。
"""
import io
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pnglite
from assets_manifest import DIRS

RES_DIR = "firmware/src/res"

# 参与固件渲染的素材目录（App 端素材不进固件）
FIRMWARE_DIRS = [
    ("assets/icons/weather", "weather", "天气图标"),
    ("assets/icons/card",    "card",    "卡片图标"),
    ("assets/icons/key",     "key",     "遥控器键位图标"),
    ("assets/icons/ui",      "ui",      "UI 小件"),
    ("assets/bitmaps",       "bitmap",  "大图素材"),
]

RGB565_MAX = 0xFFFF


def to_rgb565(r, g, b, invert=True):
    v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)
    return (RGB565_MAX - v) if invert else v


def convert(png_path, name, cat, invert=True):
    w, h, rgba = pnglite.decode(png_path)
    out = bytearray()
    for i in range(w * h):
        r, g, b, a = rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2], rgba[i * 4 + 3]
        v = to_rgb565(r, g, b, invert)
        out.append((v >> 8) & 0xFF)
        out.append(v & 0xFF)
        out.append(a)
    return w, h, bytes(out)


def gen_category():
    files = []
    outputs = []
    for d, cat, title in FIRMWARE_DIRS:
        items = None
        for dd, it, tt in DIRS:
            if dd == d:
                items = it
                title = tt
        if not items:
            continue
        lines = [
            "/* %s —— 自动生成，勿手改。" % title,
            " * 源文件: assets/%s/ 下的 PNG（源图不改这个文件）" % d.split("/")[-1],
            " * 生成器: firmware/tools/gen_assets.py",
            " * 格式: 每像素 3 字节 —— RGB565 高字节, RGB565 低字节, alpha(0..255)",
            " * 已做反显补偿（屏厂要求开 0x21，像素取反）",
            " */",
            "#ifndef RES_%s_H" % cat.upper(),
            "#define RES_%s_H" % cat.upper(),
            "#include <stdint.h>",
            "",
        ]
        for name, ew, eh, desc in items:
            src = os.path.join(d, name + ".png")
            if not os.path.exists(src):
                print("  缺素材，跳过:", src)
                continue
            w, h, px = convert(src, name, cat)
            if (w, h) != (ew, eh):
                raise SystemExit("%s 尺寸 %dx%d 与清单 %dx%d 不符" % (src, w, h, ew, eh))
            sym = "res_%s_%s" % (cat, name)
            lines.append("/* %s —— %s */" % (name, desc))
            lines.append("static const uint8_t %s[%d] = {" % (sym, len(px)))
            for i in range(0, len(px), 12):
                lines.append("    " + ", ".join("0x%02X" % b for b in px[i:i + 12]) + ",")
            lines.append("};")
            lines.append("")
            files.append((cat, name, sym, w, h, desc))
        lines.append("#endif")
        lines.append("")
        os.makedirs(RES_DIR, exist_ok=True)
        outputs.append((os.path.join(RES_DIR, "res_%s.h" % cat), chr(10).join(lines)))
    return files, outputs


def gen_index(files):
    lines = [
        "/* 素材索引 —— 自动生成，勿手改。",
        " * 生成器: firmware/tools/gen_assets.py",
        " * 用法: res_image(\"weather_clear\") 取图；查不到返回 NULL。",
        " */",
        "#ifndef RES_IMAGES_H",
        "#define RES_IMAGES_H",
        "#include <stdint.h>",
        "",
    ]
    for _dir, cat, _title in FIRMWARE_DIRS:
        lines.append("#include \"res_%s.h\"" % cat)
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    const char *name;")
    lines.append("    const uint8_t *px;   /* RGB565 高, RGB565 低, alpha */")
    lines.append("    uint16_t w;")
    lines.append("    uint16_t h;")
    lines.append("} res_img_t;")
    lines.append("")
    lines.append("static const res_img_t res_images[] = {")
    for cat, name, sym, w, h, desc in files:
        # 清单里 card_*/key_*/ui_* 名字自带类前缀，不能再拼一次（否则查不到图）
        key = name if name.startswith(cat + "_") else cat + "_" + name
        lines.append("    { \"%s\", %s, %d, %d },  /* %s */" % (key, sym, w, h, desc))
    lines.append("};")
    lines.append("")
    lines.append("#define RES_IMAGE_COUNT (int)(sizeof(res_images) / sizeof(res_images[0]))")
    lines.append("")
    lines.append("static const res_img_t *res_image(const char *name)")
    lines.append("{")
    lines.append("    for (int i = 0; i < RES_IMAGE_COUNT; i++) {")
    lines.append("        const char *a = res_images[i].name;")
    lines.append("        const char *b = name;")
    lines.append("        while (*a && *b && *a == *b) { a++; b++; }")
    lines.append("        if (*a == 0 && *b == 0) return &res_images[i];")
    lines.append("    }")
    lines.append("    return 0;")
    lines.append("}")
    lines.append("")
    lines.append("#endif")
    lines.append("")
    return os.path.join(RES_DIR, "res_images.h"), chr(10).join(lines)


def main():
    check = "--check" in sys.argv
    files, outputs = gen_category()
    outputs.append(gen_index(files))
    total = 0
    for cat, name, sym, w, h, desc in files:
        total += w * h * 3
    bad = []
    for path, text in outputs:
        cur = io.open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if check:
            if cur != text:
                bad.append(path)
        else:
            io.open(path, "w", encoding="utf-8").write(text)
    if check:
        if bad:
            print("素材数组与源 PNG 不一致：")
            for pp in bad:
                print("   " + pp)
            print("重跑 python3 firmware/tools/gen_assets.py")
            return 1
        print("素材数组与源 PNG 一致（%d 个素材，%.1fKB）" % (len(files), total / 1024.0))
        return 0
    print("已生成 %s：%d 个素材，合计 %d 字节（%.1fKB）" %
          (RES_DIR, len(files), total, total / 1024.0))
    return 0


if __name__ == "__main__":
    sys.exit(main())
