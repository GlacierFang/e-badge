#!/usr/bin/env python3
"""抽取固件要用的 16x16 汉字子集，生成 C 数组。

事实来源: firmware/tools/unifont_subset.hex（仓内，离线可用）
全量源:   GNU Unifont 15.1.05（unifoundry.com/pub/unifont/）
输出:     firmware/src/res/font_cjk16.h

用法（在仓库根执行）:
    python3 firmware/tools/gen_cjk_font.py            # 生成
    python3 firmware/tools/gen_cjk_font.py --check    # CI 校验（离线）
    python3 firmware/tools/gen_cjk_font.py --extend   # 从全量 Unifont 扩充子集（需联网）

许可: Unifont 为 GPLv2 + 字体例外条款（字形数据可单独分发），义务见 THIRD_PARTY_NOTICES.md
"""
import gzip
import hashlib
import io
import os
import sys
import urllib.request

URL = ("https://unifoundry.com/pub/unifont/unifont-15.1.05/font-builds/"
       "unifont-15.1.05.hex.gz")
SHA256 = "bebdcabd07a26e1b7162c58c1dc5f43a4c65a303bbcd2a45e3ba41f5ff5f7124"

HERE = os.path.dirname(os.path.abspath(__file__))
SUBSET = os.path.join(HERE, "unifont_subset.hex")
CACHE = "/tmp/unifont-15.1.05.hex"
OUT = "firmware/src/res/font_cjk16.h"

CHARSET = (
    "图库时钟天气码二维木鱼转盘氛围灯遥控器通知词倒计日历农节气"
    "选择确认返回上下张内空满已暂停始结束秒分年月日初十五廿三"
    "星期正二四五六七八九冬腊闰明后前今昨"
    "晴多云阴毛雨小中大冻雪阵雷暴雹体感最高最低升降"
    "功德再来一次微信扫灯光效果呼吸跑马已连接未"
    "公历生日纪念剩余请稍等错误重试"
    "空间图片卡片电量满度"
    "也要好好吃饭呀晚安专注中单击转动轴滚火锅鸡腿睡觉摸鱼"
    "第周礼开关模式度结果指针选项始停继完超时提醒待办"
    "微信联系信朋友家人同事下午早上今天明天昨天星期"
    "闰距离开"
    "寒惊蛰分清谷芒种暑处露霜降冬雪"
    "至带"
)


def gb2312_level1():
    # GB2312 一级汉字（3755 个常用字）—— 覆盖日常中文
    # 区 16..55（第一个字节 0xB0..0xD7），每个区 94 个字
    out = []
    for hi in range(0xB0, 0xD8):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes([hi, lo]).decode('gb2312')
            except UnicodeDecodeError:
                continue
            out.append(ch)
    return out

def download_full():
    """下载全量 Unifont 到缓存（仅 --extend 需要）。"""
    if os.path.exists(CACHE):
        return CACHE
    print("下载 Unifont ...")
    raw = urllib.request.urlopen(URL, timeout=180).read()
    with gzip.open(io.BytesIO(raw), "rb") as f:
        data = f.read()
    with open(CACHE, "wb") as f:
        f.write(data)
    return CACHE


def verify(path):
    """钉死校验：全量源文件比对记录的 sha256。"""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    if SHA256 and h.hexdigest() != SHA256:
        raise SystemExit("Unifont 源文件校验失败: %s (期望 %s)" % (h.hexdigest(), SHA256))


def parse_glyphs(path):
    """解析 .hex：返回 {codepoint: hexdata}（只要 16x16 的 32 字节字形）"""
    out = {}
    with io.open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if ":" not in line:
                continue
            cps, hexdata = line.strip().split(":", 1)
            try:
                cp = int(cps, 16)
                data = bytes.fromhex(hexdata)
            except ValueError:
                continue
            if len(data) != 32:
                continue
            out[cp] = hexdata
    return out


def extend_subset():
    """从全量 Unifont 抽取 CHARSET 里的字，重写子集文件（子集是事实来源）。"""
    path = download_full()
    verify(path)
    glyphs = parse_glyphs(path)
    need, missing, seen = [], [], set()
    for ch in list(CHARSET) + gb2312_level1():
        cp = ord(ch)
        if cp in seen:
            continue
        seen.add(cp)
        if cp not in glyphs:
            missing.append(ch)
            continue
        need.append((cp, glyphs[cp]))
    need.sort()
    with io.open(SUBSET, "w", encoding="utf-8") as out:
        out.write("# Unifont 16x16 子集（固件实际用到的字）—— 自动生成，勿手改" + chr(10))
        out.write("# 源: GNU Unifont 15.1.05  许可: GPLv2 + 字体例外条款" + chr(10))
        out.write("# 格式: CODEPOINT:HEXDATA（64 个 hex 字符 = 32 字节）" + chr(10))
        for cp, hexdata in need:
            out.write("%04X:%s" % (cp, hexdata) + chr(10))
    if missing:
        print("缺字（Unifont 里没有）: " + " ".join(missing))
    return len(need)


def build():
    glyphs = parse_glyphs(SUBSET)
    need, missing, seen = [], [], set()
    for ch in list(CHARSET) + gb2312_level1():
        cp = ord(ch)
        if cp in seen:
            continue
        seen.add(cp)
        if cp not in glyphs:
            missing.append(ch)
            continue
        need.append((cp, ch, glyphs[cp]))
    need.sort(key=lambda x: x[0])
    if missing:
        print("缺字（不在子集里，先跑 --extend）: " + " ".join(missing))
    L = []
    L.append("/* 16x16 汉字点阵 —— 自动生成，勿手改。")
    L.append(" * 源文件: firmware/tools/unifont_subset.hex（GNU Unifont 15.1.05）")
    L.append(" * 生成器: firmware/tools/gen_cjk_font.py")
    L.append(" * 收录: 固件 UI 实际用到的 %d 个字，按 codepoint 升序，二分查找" % len(need))
    L.append(" * 格式: 每字 32 字节（16x16，1bpp，每行 2 字节，bit7 = 最左像素）")
    L.append(" */")
    L.append("#ifndef FONT_CJK16_H")
    L.append("#define FONT_CJK16_H")
    L.append("#include <stdint.h>")
    L.append("")
    L.append("typedef struct {")
    L.append("    uint32_t cp;")
    L.append("    uint8_t bits[32];")
    L.append("} cjk_glyph_t;")
    L.append("")
    L.append("static const cjk_glyph_t font_cjk16[%d] = {" % len(need))
    for cp, ch, hexdata in need:
        vals = [int(hexdata[i:i + 2], 16) for i in range(0, 64, 2)]
        L.append("    { 0x%04X, { %s } },  /* %s */"
                 % (cp, ", ".join("0x%02X" % b for b in vals), ch))
    L.append("};")
    L.append("")
    L.append("#define FONT_CJK16_COUNT %d" % len(need))
    L.append("")
    L.append("#endif")
    L.append("")
    return chr(10).join(L), need


def main():
    if "--extend" in sys.argv:
        n = extend_subset()
        print("子集已更新: %d 字 -> %s" % (n, SUBSET))
        return 0
    text, need = build()
    if "--check" in sys.argv:
        cur = io.open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if cur != text:
            print("字库生成文件与源文件不一致：重跑 python3 firmware/tools/gen_cjk_font.py")
            return 1
        print("汉字子集与源文件一致（%d 字）" % len(need))
        return 0
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    io.open(OUT, "w", encoding="utf-8").write(text)
    print("已生成 %s：%d 字，%d 字节" % (OUT, len(need), len(need) * 36))
    return 0


if __name__ == "__main__":
    sys.exit(main())
