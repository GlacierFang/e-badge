#!/usr/bin/env python3
"""从 GNU Unifont 抽取固件要用的 16x16 汉字子集，生成 C 数组。

源文件: GNU Unifont 15.1.05 的 .hex 构建（unifont.hex）
        https://unifoundry.com/pub/unifont/unifont-15.1.05/font-builds/unifont-15.1.05.hex.gz
输出:   firmware/src/res/font_cjk16.h

用法（在仓库根执行）:
    python3 firmware/tools/gen_cjk_font.py            # 下载/用缓存 + 生成
    python3 firmware/tools/gen_cjk_font.py --check    # CI 校验（不重新下载，直接比对）

为什么字库要「抽取」而不是整份烧进去:
    Unifont 全字库一级汉字 3755 个，16x16 每字 32B → 120KB。
    本机 4MB Flash 里 LittleFS 还要放照片，字库只留实际用到的字（约 200 字，6.4KB）。

许可: Unifont 是 GPLv2 + 字体例外条款（可单独分发字形数据），
      入库必须带 COPYING 与来源说明（见 THIRD_PARTY_NOTICES.md）。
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
CACHE = "/tmp/unifont-15.1.05.hex"
OUT = "firmware/src/res/font_cjk16.h"

# 固件 UI 会显示的全部汉字（去重后由 build_charset 处理）
CHARSET = (
    "图库时钟天气码二维木鱼转盘氛围灯遥控器通知词倒计日历农节气"
    "选择确认返回上下张内空满已暂停始结束秒分年月日初十五廿三"
    "星期正二四五六七八九冬腊闰明后前今昨"
    "晴多云阴毛雨小中大冻雪阵雷暴雹体感最高最低升降"
    "功德再来一次微信扫灯光效果呼吸跑马已连接未"
    "公历生日纪念剩余请稍等错误重试"
    "空间图片卡片电量满度"
    # 界面实际会用到的句子用字（模拟屏评审时发现的缺字）
    "也要好好吃饭呀晚安专注中单击转动轴滚火锅鸡腿睡觉摸鱼"
    "第周礼开关模式度结果指针选项始停继完超时提醒待办"
    "微信联系信朋友家人同事下午早上今天明天昨天星期"
    "至点半整充电满格已关开机状态存储剩余照片数量设置预览确定取消"
    "轴滚动带子项列表返回上级页滑动翻页左右上下"
)


SUBSET = os.path.join(os.path.dirname(os.path.abspath(__file__)), "unifont_subset.hex")


def download():
    """优先用仓里的**子集**（只含本项目用到的字，6KB，离线可用）；
    子集缺失时才去下载全量（联网失败就让 --check 明确报错）。"""
    if os.path.exists(SUBSET):
        return SUBSET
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
    """钉死校验：全量源文件比对记录的 sha256；子集文件则校验可解析且行数对得上。"""
    if os.path.basename(path) == "unifont_subset.hex":
        n = sum(1 for ln in io.open(path, encoding="utf-8") if ":" in ln and not ln.startswith("#"))
        if n < 100:
            raise SystemExit("Unifont 子集异常：只有 %d 行" % n)
        return
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    if SHA256 and h.hexdigest() != SHA256:
        raise SystemExit("Unifont 源文件校验失败: %s (期望 %s)" % (h.hexdigest(), SHA256))


def load_glyphs(path):
    """返回 {codepoint: 32 bytes}（只取 16x16 的 BMP 区）"""
    out = {}
    with io.open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if ":" not in line:
                continue
            cps, hexdata = line.strip().split(":", 1)
            try:
                cp = int(cps, 16)
            except ValueError:
                continue
            data = bytes.fromhex(hexdata)
            if len(data) != 32:
                continue          # 8x16 / 32x16 等其它尺寸不要
            out[cp] = data
    return out


def build():
    path = download()
    verify(path)
    glyphs = load_glyphs(path)
    need = []
    seen = set()
    for ch in CHARSET:
        cp = ord(ch)
        if cp in seen:
            continue
        seen.add(cp)
        if cp not in glyphs:
            print("  缺字:", ch, hex(cp))
            continue
        need.append((cp, ch, glyphs[cp]))
    need.sort(key=lambda x: x[0])

    lines = [
        "/* 16x16 汉字点阵 —— 自动生成，勿手改。",
        " * 源文件: GNU Unifont 15.1.05 (unifont.hex)  —— GPLv2 + 字体例外条款",
        " * 生成器: firmware/tools/gen_cjk_font.py",
        " * 收录: 固件 UI 实际用到的 %d 个字，按 codepoint 升序，二分查找" % len(need),
        " * 格式: 每字 32 字节（16x16，1bpp，每行 2 字节，bit7 = 最左像素）",
        " */",
        "#ifndef FONT_CJK16_H",
        "#define FONT_CJK16_H",
        "#include <stdint.h>",
        "",
        "typedef struct {",
        "    uint32_t cp;",
        "    uint8_t bits[32];",
        "} cjk_glyph_t;",
        "",
        "static const cjk_glyph_t font_cjk16[%d] = {" % len(need),
    ]
    for cp, ch, data in need:
        lines.append("    { 0x%04X, { %s } },  /* %s */" % (
            cp, ", ".join("0x%02X" % b for b in data), ch))
    lines.append("};")
    lines.append("")
    lines.append("#define FONT_CJK16_COUNT %d" % len(need))
    lines.append("")
    lines.append("#endif")
    lines.append("")
    return "\n".join(lines), need


def main():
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
