#!/usr/bin/env python3
"""固件 UI 模拟渲染器（host 侧）—— 把 11 张卡的构图拼成图给人看。

为什么要有它:
    没有真机时，**图**比坐标表有用得多 —— 构图不对，改图，改完再拼一张，
    比对着 240x240 的坐标脑补强得多。

它用的东西和固件完全同源:
    素材  -> assets/*.png（再经 gen_assets.convert，含反显补偿）
    字库  -> firmware/src/gfx/fonts.h（ASCII 四档）
             firmware/src/res/font_cjk16.h（Unifont 汉字子集）
输出: docs/preview/cards_mock.png（11 张卡拼版）与 docs/preview/card_<id>.png（单张）
"""
import io
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pnglite
import lunar_ref
from gen_assets import convert

W = H = 240
CENTER = (W / 2.0, H / 2.0)
SAFE_R = 105

# ---- 配色（深色主题）----
BG = (0x0E, 0x11, 0x16)
FG = (0xE8, 0xEC, 0xF2)
MUTED = (0x8A, 0x94, 0xA6)
ACCENT = (0xFF, 0xC2, 0x4B)


def parse_ascii_fonts():
    src = io.open("firmware/src/gfx/fonts.h", encoding="utf-8").read()
    out = {}
    for m in re.finditer(r"static const uint8_t font_ascii_(\w+)\[(\d+)\] = \{(.*?)\n\};", src, re.S):
        name, size, body = m.group(1), int(m.group(2)), m.group(3)
        vals = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", body)]
        out[name] = vals
    dims = {"1206": (6, 12), "1608": (8, 16), "2412": (12, 24), "3216": (16, 32)}
    return {k: (v, dims[k[-4:]][0], dims[k[-4:]][1]) for k, v in out.items()}


def parse_cjk():
    src = io.open("firmware/src/res/font_cjk16.h", encoding="utf-8").read()
    out = {}
    for m in re.finditer(r"\{ 0x([0-9A-Fa-f]{4}), \{ ([^}]*) \} \},  /\* (.) \*/", src):
        cp = int(m.group(1), 16)
        vals = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2))]
        out[cp] = vals
    return out


ASCII = parse_ascii_fonts()
CJK = parse_cjk()


class Canvas:
    def __init__(self, w=W, h=H, bg=BG):
        self.w, self.h = w, h
        self.px = bytearray(w * h * 4)
        for i in range(w * h):
            self.px[i * 4] = bg[0]
            self.px[i * 4 + 1] = bg[1]
            self.px[i * 4 + 2] = bg[2]
            self.px[i * 4 + 3] = 255

    def blend(self, x, y, rgb, a=255):
        if x < 0 or y < 0 or x >= self.w or y >= self.h or a <= 0:
            return
        i = (y * self.w + x) * 4
        if a >= 255:
            self.px[i], self.px[i + 1], self.px[i + 2] = rgb
            return
        inv = 255 - a
        self.px[i] = (rgb[0] * a + self.px[i] * inv) // 255
        self.px[i + 1] = (rgb[1] * a + self.px[i + 1] * inv) // 255
        self.px[i + 2] = (rgb[2] * a + self.px[i + 2] * inv) // 255

    def fill_rect(self, x, y, w, h, rgb, a=255):
        for j in range(int(y), int(y + h)):
            for i in range(int(x), int(x + w)):
                self.blend(i, j, rgb, a)

    def fill_circle(self, cx, cy, r, rgb, a=255):
        for j in range(int(cy - r), int(cy + r) + 1):
            for i in range(int(cx - r), int(cx + r) + 1):
                if (i - cx) ** 2 + (j - cy) ** 2 <= r * r:
                    self.blend(i, j, rgb, a)

    def ring(self, cx, cy, r, thick, rgb, a=255):
        outer = r * r
        inner = (r - thick) ** 2
        for j in range(int(cy - r), int(cy + r) + 1):
            for i in range(int(cx - r), int(cx + r) + 1):
                d = (i - cx) ** 2 + (j - cy) ** 2
                if inner <= d <= outer:
                    self.blend(i, j, rgb, a)

    def arc(self, cx, cy, r, deg0, deg1, thick, rgb, a=255):
        step = 0.6
        deg = deg0
        while deg <= deg1:
            rad = math.radians(deg)
            x = cx + r * math.cos(rad)
            y = cy + r * math.sin(rad)
            for t in range(thick):
                self.blend(int(x), int(y - t + thick // 2), rgb, a)
                self.blend(int(x), int(y), rgb, a)
            deg += step

    def line(self, x0, y0, x1, y1, rgb, a=255, w=1):
        n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
        for k in range(n + 1):
            x = x0 + (x1 - x0) * k / n
            y = y0 + (y1 - y0) * k / n
            for ox in range(w):
                for oy in range(w):
                    self.blend(int(x + ox), int(y + oy), rgb, a)

    def text_ascii(self, x, y, s, font, rgb, a=255):
        data, fw, fh = ASCII[font]
        bpc = ((fw + 7) // 8) * fh
        for ch in s:
            idx = ord(ch) - 32
            if 0 <= idx < len(data) // bpc:
                for row in range(fh):
                    for col in range(fw):
                        byte = data[idx * bpc + row * ((fw + 7) // 8) + (col >> 3)]
                        # **这套点阵是 bit0 在左**（屏厂字库惯例，反过来会左右镜像）
                        if (byte >> (col & 7)) & 1:
                            self.blend(int(x + col), int(y + row), rgb, a)
            x += fw + 1

    def rect_outline(self, x, y, w, h, rgb, a=255):
        self.line(x, y, x + w - 1, y, rgb, a)
        self.line(x, y + h - 1, x + w - 1, y + h - 1, rgb, a)
        self.line(x, y, x, y + h - 1, rgb, a)
        self.line(x + w - 1, y, x + w - 1, y + h - 1, rgb, a)

    def text_cjk(self, x, y, s, rgb, a=255):
        for ch in s:
            cp = ord(ch)
            if cp < 0x80:
                # ASCII 走 8x16 字库（与固件一致）
                self.text_ascii(x, y, ch, "1608", rgb)
                x += 9
                continue
            bits = CJK.get(cp)
            if bits:
                for row in range(16):
                    for col in range(16):
                        byte = bits[row * 2 + (col >> 3)]
                        if (byte >> (7 - (col & 7))) & 1:
                            self.blend(int(x + col), int(y + row), rgb, a)
            x += 17

    def text_center(self, y, s, font, rgb, a=255):
        data, fw, fh = ASCII[font]
        w = len(s) * (fw + 1) - 1
        self.text_ascii((self.w - w) / 2, y, s, font, rgb, a)

    def text_cjk_center(self, y, s, rgb, a=255):
        # 混合文本按固件同规则算宽度：ASCII 9px / 中文 17px（少算最后 1px 间距）
        w = 0
        for ch in s:
            w += 9 if ord(ch) < 0x80 else 17
        w = max(0, w - 1)
        self.text_cjk((self.w - w) / 2, y, s, rgb, a)

    def image(self, path, x, y, scale=1):
        """贴素材（含 alpha 混合；素材已做反显补偿，这里还原成设计原色）"""
        w, h, px = convert(path, os.path.basename(path), "mock", invert=True)
        for j in range(h):
            for i in range(w):
                o = (j * w + i) * 3
                v = 0xFFFF - ((px[o] << 8) | px[o + 1])
                a = px[o + 2]
                r = ((v >> 11) & 0x1F) << 3
                g = ((v >> 5) & 0x3F) << 2
                b = (v & 0x1F) << 3
                for sy in range(scale):
                    for sx in range(scale):
                        self.blend(int(x + i * scale + sx), int(y + j * scale + sy), (r, g, b), a)

    def bg_gradient(self, base=BG, boost=1.06):
        """背景纵深：中心亮度 +6% 的径向渐变（与固件 gfx.c 的 s_grad 表同构）"""
        for j in range(self.h):
            for i in range(self.w):
                d = math.hypot(i - CENTER[0], j - CENTER[1]) / 118.0
                if d > 1.0:
                    d = 1.0
                k = boost - (boost - 1.0) * d * d
                self.blend(i, j, (int(base[0] * k + 0.5), int(base[1] * k + 0.5), int(base[2] * k + 0.5)))

    def text_center_emboss(self, y, s, font, fg, shadow):
        """大字浮雕：暗色在 (+1,+1) 画一遍，正色再画一遍"""
        data, fw, fh = ASCII[font]
        w = len(s) * (fw + 1) - 1
        x = (self.w - w) / 2
        self.text_ascii(x + 1, y + 1, s, font, shadow)
        self.text_ascii(x, y, s, font, fg)

    def text_emboss(self, x, y, s, font, fg, shadow):
        """左对齐版浮雕"""
        self.text_ascii(x + 1, y + 1, s, font, shadow)
        self.text_ascii(x, y, s, font, fg)

    def image_scaled(self, path, cx, cy, pct):
        """按百分比缩放贴图（居中）—— 对应固件 gfx_draw_res_scaled"""
        w, h, px = convert(path, os.path.basename(path), "mock", invert=True)
        dw = max(1, w * pct // 100)
        dh = max(1, h * pct // 100)
        ox = cx - dw // 2
        oy = cy - dh // 2
        for j in range(dh):
            sy = j * h // dh
            for i in range(dw):
                sx = i * w // dw
                o = (sy * w + sx) * 3
                v = 0xFFFF - ((px[o] << 8) | px[o + 1])
                a = px[o + 2]
                r = ((v >> 11) & 0x1F) << 3
                g = ((v >> 5) & 0x3F) << 2
                b = (v & 0x1F) << 3
                self.blend(ox + i, oy + j, (r, g, b), a)

    def moon(self, cx, cy, r, pct):
        """月相盘：球面法线 + 光向（与固件 moon_render 同算法）"""
        f = max(0.0, min(1.0, pct / 100.0))
        ca = 2.0 * f - 1.0
        sa = math.sqrt(max(0.0, 1.0 - ca * ca))
        for j in range(-r, r + 1):
            for i in range(-r, r + 1):
                d2 = (i * i + j * j) / float(r * r)
                if d2 > 1.0:
                    continue
                X = i / float(r)
                Y = j / float(r)
                Z = math.sqrt(1.0 - d2)
                lit = (X * sa + Z * ca) > 0
                self.blend(int(cx + i), int(cy + j), FG if lit else BG)

    def round_mask(self):
        """把圆外压暗（屏幕是圆的）"""
        for j in range(self.h):
            for i in range(self.w):
                d = (i - CENTER[0]) ** 2 + (j - CENTER[1]) ** 2
                if d > (W / 2.0) ** 2:
                    i4 = (j * self.w + i) * 4
                    self.px[i4 + 3] = 0

    def save(self, path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        pnglite.encode_rgba(path, self.w, self.h, self.px)
        return path


# ===================== 各卡构图（2026-12-21 视觉升级定稿） =====================
# 与固件同构：外环 r=100 / 大字 16x32 @96 / 次行 16x16 @146 / 末行 16x16 @170
# accent 只表示「这一张唯一的焦点」，其余一律 fg / muted。
LINE = (0x3A, 0x42, 0x52)
SHADOW = (0x06, 0x07, 0x0A)
RING_R = 100


def cjk_width(s):
    w = 0
    for ch in s:
        w += 9 if ord(ch) < 0x80 else 17
    return max(0, w - 1)


def card_ring(c):
    c.ring(CENTER[0], CENTER[1], RING_R, 3, LINE)


def card_progress(c, deg):
    if deg <= 0:
        return
    c.arc(CENTER[0], CENTER[1], RING_R, -90, -90 + min(deg, 360), 3, ACCENT)


def card_big(c, y, s):
    c.text_center_emboss(y, s, "3216", FG, SHADOW)


def card_gallery(c):
    """图库：照片在 App 端已裁成圆形 -> 设备上铺满整个圆屏（例外：不套骨架）"""
    for j in range(H):
        for i in range(W):
            if (i - 120) ** 2 + (j - 120) ** 2 > 120 * 120:
                continue
            t = j / float(H)
            if t < 0.62:
                k = t / 0.62
                rgb = (int(0x5A + 0x60 * k), int(0x8A + 0x50 * k), int(0xC8 + 0x20 * k))
            else:
                k = (t - 0.62) / 0.38
                rgb = (int(0x3E + 0x28 * k), int(0x6E + 0x30 * k), int(0x3A + 0x18 * k))
            c.blend(i, j, rgb)
    c.fill_circle(168, 66, 16, (0xFF, 0xD2, 0x7A))
    c.fill_circle(168, 66, 12, (0xFF, 0xE8, 0xB0))
    for i in range(W):
        h1 = 150 + int(18 * (1 - abs(i - 70) / 90.0))
        h2 = 168 + int(14 * (1 - abs(i - 170) / 80.0))
        for j in range(h1, H):
            if (i - 120) ** 2 + (j - 120) ** 2 <= 120 * 120:
                c.blend(i, j, (0x2E, 0x46, 0x38))
        for j in range(h2, H):
            if (i - 120) ** 2 + (j - 120) ** 2 <= 120 * 120:
                c.blend(i, j, (0x24, 0x38, 0x2C))


def card_clock(c):
    """时钟：外环 + 一天进度弧 + 60 个秒刻度点 + 大字时间 + 日期 + 星期"""
    c.bg_gradient()
    card_ring(c)
    card_progress(c, int(360.0 * 980 / 1440.0))
    for s in range(60):
        rad = math.radians(s * 6.0 - 90.0)
        x = CENTER[0] + 92.0 * math.cos(rad)
        y = CENTER[1] + 92.0 * math.sin(rad)
        c.fill_circle(x, y, 1, ACCENT if s == 20 else LINE)
    card_big(c, 96, "16:20")
    c.text_cjk_center(146, "12月17日", MUTED)
    c.text_cjk_center(170, "周四", MUTED)


def card_weather(c):
    """天气：图标挪到顶部 + 大字温度 + 天气文案 + 月相（小月盘 + 文字）"""
    c.bg_gradient()
    card_ring(c)
    c.image_scaled("assets/icons/weather/partly.png", 120, 54, 150)
    card_progress(c, 85 * 360 // 100)
    # 大字温度 + 小号单位（字库里没有 °C，度号手绘小空心圆）
    s = "28"
    nw = len(s) * 17 - 1
    x0 = (W - (nw + 6 + 16)) // 2
    c.text_emboss(x0, 96, s, "3216", FG, SHADOW)
    dx = x0 + nw + 6
    c.ring(dx + 2, 96 + 8, 2, 1, FG)
    c.text_ascii(dx + 7, 96 + 16, "C", "1608", FG)
    c.text_cjk_center(146, "多云", MUTED)
    s = "月相 85%"
    w = cjk_width(s)
    mx = (W - (w + 24)) / 2
    c.moon(mx + 8, 178, 8, 85)
    c.text_cjk(mx + 22, 170, s, MUTED)


def card_woodfish(c):
    """木鱼：图形上移 + 大字功德数 + 「功德」"""
    c.bg_gradient()
    c.image_scaled("assets/bitmaps/woodfish.png", 120, 58, 75)
    card_big(c, 96, "1024")
    c.text_cjk_center(146, "功德", MUTED)


def card_lamp(c):
    """氛围灯：全屏纯色（例外：不套骨架，也没有 MARQUEE 英文）"""
    for j in range(H):
        for i in range(W):
            d = math.hypot(i - CENTER[0], j - CENTER[1]) / (W / 2.0)
            k = max(0.0, 1.0 - d)
            r = int(0xFF * (0.75 + 0.25 * k))
            g = int(0xB0 * (0.7 + 0.3 * k))
            b = int(0x50 * (0.6 + 0.4 * k))
            c.blend(i, j, (r, g, b))


def card_timer(c):
    """倒计时：外环 + 已用进度弧 + 大字倒计时 + 状态 + 总时长"""
    c.bg_gradient()
    card_ring(c)
    card_progress(c, int(360.0 * 0.62))
    card_big(c, 96, "24:59")
    c.text_cjk_center(146, "进行中", MUTED)
    c.text_cjk_center(170, "共 25 分钟", MUTED)


def card_calendar(c):
    """日历：顶部小字（月份 + 节气）+ 大字日 + 农历（accent）+ 星期"""
    import datetime
    now = datetime.datetime.combine(datetime.date.today(), datetime.time())
    lmonth, lday, isleap, lname, ldayname = lunar_ref.to_lunar(now)
    term, next_term, left = lunar_ref.current_term(now)

    c.bg_gradient()
    card_ring(c)
    if term:
        top = "%d月|%s" % (now.month, term)
    else:
        top = "%d月|距%s%d天" % (now.month, next_term, left)
    c.text_cjk_center(52, top, MUTED)
    card_big(c, 96, "%d" % now.day)
    c.text_cjk_center(146, ("闰" if isleap else "") + lname + ldayname, ACCENT)
    wd = ["周日", "周一", "周二", "周三", "周四", "周五", "周六"]
    c.text_cjk_center(170, wd[now.weekday()], MUTED)


def card_reset(c):
    """重置设备：图标 + 「重置设备」+ 「6 秒内再点一次确认」"""
    c.bg_gradient()
    c.image_scaled("assets/icons/ui/ui_check.png", 120, 96, 200)
    c.text_cjk_center(146, "重置设备", FG)
    c.text_cjk_center(170, "6 秒内再点一次确认", MUTED)


def card_menu(c):
    """功能选择菜单：徽章圆衬 + 当前项放大 + 三角光标 + 内收箭头 + 底部进度点"""
    # 底板：卡片同款渐变，再压暗一档
    c.bg_gradient()
    for j in range(H):
        for i in range(W):
            c.blend(i, j, (0, 0, 0), 90)

    # 光标三角（尖朝下指着当前项）
    c.image("assets/icons/ui/ui_cursor.png", 108, 42, 1)

    sel = 1  # 当前选中：时钟
    items = [("card_gallery", "图库"), ("card_clock", "时钟"), ("card_weather", "天气")]
    xs = [34, 96, 158]
    # 先画徽章底衬
    for k, (icon, label) in enumerate(items):
        cx = xs[k] + 24
        if k == 1:
            c.fill_circle(cx, 104, 31, ACCENT, 26)
            c.ring(cx, 104, 31, 1, ACCENT)
        else:
            c.ring(cx, 104, 29, 1, LINE)
    # 再画图标与文字
    for k, (icon, label) in enumerate(items):
        cx = xs[k] + 24
        c.image_scaled("assets/icons/card/%s.png" % icon, cx, 104, 125 if k == 1 else 100)
        w = cjk_width(label)
        c.text_cjk(cx - w / 2, 150, label, FG if k == 1 else MUTED)

    # 左右提示箭头（内收）
    c.image("assets/icons/ui/ui_arrow_left.png", 2, 108, 1)
    c.image("assets/icons/ui/ui_arrow_right.png", W - 28, 108, 1)

    # 底部进度点：当前项 accent 实心
    for i in range(8):
        cx = 120 + (i - 7 // 2) * 14
        if i == sel:
            c.fill_rect(cx - 2, 196, 5, 5, ACCENT)
        else:
            c.fill_rect(cx - 1, 197, 3, 3, LINE)


CARDS = [
    (0, "gallery", card_gallery), (1, "clock", card_clock), (2, "weather", card_weather),
    (3, "woodfish", card_woodfish), (4, "lamp", card_lamp), (5, "timer", card_timer),
    (6, "calendar", card_calendar), (7, "reset", card_reset), (8, "menu", card_menu),
]


def check_charset():
    """自检：构图里会显示的汉字是否都在字库子集里。

    缺字的后果不是报错，而是渲染成半个字或空白。所以渲染前先查一遍。
    """
    src = io.open("firmware/tools/mock_cards.py", encoding="utf-8").read()
    _a = src.index("# ===================== 各卡构图")
    _b = src.index("def check_charset():")
    body = src[_a:_b]
    used = set()
    in_doc = False
    for raw in body.split(chr(10)):
        cnt = raw.count(chr(34) * 3)
        if cnt:
            if cnt % 2 == 1:
                in_doc = not in_doc
            continue
        if in_doc:
            continue
        line = raw.split("#")[0]
        for lit in line.split(chr(34))[1::2]:
            for ch in lit:
                if ord(ch) > 0x2000:
                    used.add(ch)
    missing = sorted(c2 for c2 in used if ord(c2) not in CJK)
    if missing:
        print("字库缺字（渲染不出来）: " + " ".join(missing))
    else:
        print("字库覆盖自检: 构图显示用字 %d 个，全部命中" % len(used))
    return missing


def main():
    check_charset()
    tiles = []
    for cid, name, fn in CARDS:
        c = Canvas()
        fn(c)
        c.round_mask()
        c.save("docs/preview/card_%d_%s.png" % (cid, name))
        tiles.append(c)

    cols = 4
    rows = (len(tiles) + cols - 1) // cols
    gap = 10
    sheet = Canvas(cols * (W + gap) + gap, rows * (H + gap) + gap, (0x08, 0x0A, 0x0E))
    for idx, t in enumerate(tiles):
        r, cc = divmod(idx, cols)
        ox = gap + cc * (W + gap)
        oy = gap + r * (H + gap)
        for y in range(H):
            for x in range(W):
                i = (y * W + x) * 4
                a = t.px[i + 3]
                if a:
                    sheet.blend(ox + x, oy + y, (t.px[i], t.px[i + 1], t.px[i + 2]), a)
    sheet.save("docs/preview/cards_mock.png")
    print("已生成 docs/preview/cards_mock.png（%d 张卡）与单张 card_<id>_<name>.png" % len(tiles))
    return 0


if __name__ == "__main__":
    sys.exit(main())
