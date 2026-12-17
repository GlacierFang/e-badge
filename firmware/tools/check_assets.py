#!/usr/bin/env python3
"""素材齐套性检查 + 各目录 README 生成。

用法（在仓库根执行）:
    python3 firmware/tools/check_assets.py              # 报告缺哪些
    python3 firmware/tools/check_assets.py --write-readme   # 生成/刷新各目录 README
    python3 firmware/tools/check_assets.py --check       # CI：缺素材就失败（素材齐备后启用）
"""
import io
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from assets_manifest import DIRS, all_items


def png_size(path):
    try:
        with open(path, "rb") as f:
            head = f.read(24)
        if head[:8] != b"\x89PNG\r\n\x1a\n":
            return None
        w, h = struct.unpack(">II", head[16:24])
        return w, h
    except Exception:
        return None


def write_readme():
    for d, items, title in DIRS:
        os.makedirs(d, exist_ok=True)
        lines = ["# " + title, ""]
        lines.append("固件端素材：**彩色 RGBA + 透明底**（保留抗锯齿边缘）；仅 UI 小件为单色 1bpp。App 端为彩色。")
        lines.append("文件名与尺寸**不得改动**（固件按名字与尺寸引用）。")
        lines.append("")
        lines.append("| 文件 | 尺寸 | 用途 | 状态 |")
        lines.append("|---|---|---|---|")
        for name, w, h, desc in items:
            path = os.path.join(d, name + ".png")
            size = png_size(path)
            if size is None:
                state = "缺"
            elif size != (w, h):
                state = "**尺寸不符 %dx%d**" % size
            else:
                state = "OK"
            lines.append("| `%s.png` | %dx%d | %s | %s |" % (name, w, h, desc, state))
        lines.append("")
        lines.append("本目录由 `firmware/tools/check_assets.py --write-readme` 生成，请勿手改。")
        lines.append("")
        io.open(os.path.join(d, "README.md"), "w", encoding="utf-8").write("\n".join(lines))
    print("已刷新各目录 README")


def report():
    missing, wrong = [], []
    for d, name, w, h, desc in all_items():
        path = os.path.join(d, name + ".png")
        if not os.path.exists(path):
            missing.append(path)
            continue
        size = png_size(path)
        if size is None:
            wrong.append((path, "不是合法 PNG"))
        elif size != (w, h):
            wrong.append((path, "尺寸 %dx%d，应为 %dx%d" % (size[0], size[1], w, h)))
    total = len(list(all_items()))
    print("素材总数: %d" % total)
    if missing:
        print("缺 %d 个:" % len(missing))
        for p in missing:
            print("   " + p)
    if wrong:
        print("尺寸/格式不对 %d 个:" % len(wrong))
        for p, why in wrong:
            print("   %s —— %s" % (p, why))
    if not missing and not wrong:
        print("全部齐备 ✓")
        return 0
    print("（占位文件不算数：占位是 0 字节或不合规 PNG，会被算成缺失）")
    return 1


def main():
    if "--write-readme" in sys.argv:
        write_readme()
        return 0
    if "--check" in sys.argv:
        rc = report()
        return rc
    report()
    return 0


if __name__ == "__main__":
    sys.exit(main())
