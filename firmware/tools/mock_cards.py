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
        w = len(s) * 17 - 1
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


# ===================== 各卡构图 =====================

def card_gallery(c):
    """图库：照片在 App 端已裁成圆形 → 设备上**铺满整个圆屏**，四周无框"""
    # 模拟一张铺满的圆形照片（天空渐变 + 地面 + 太阳）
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
    # 山（远山近山）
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
    """时钟：上半弧进度 + 中央大数字 + 下方日期"""
    c.arc(CENTER[0], CENTER[1], 100, 200, 340, 3, (0x3A, 0x42, 0x52))
    c.arc(CENTER[0], CENTER[1], 100, 200, 288, 3, ACCENT)
    c.text_center(96, "16:20", "3216", FG)
    c.text_cjk_center(146, "十二月十七", MUTED)
    c.text_cjk_center(170, "周四", MUTED)


def card_weather(c):
    """天气月相：上弧日出日落 + 下弧月相 + 温度与天气图标"""
    c.arc(CENTER[0], CENTER[1], 100, 200, 340, 3, (0x3A, 0x42, 0x52))
    c.arc(CENTER[0], CENTER[1], 100, 200, 262, 3, ACCENT)
    c.arc(CENTER[0], CENTER[1], 100, 20, 160, 3, (0x3A, 0x42, 0x52))
    c.arc(CENTER[0], CENTER[1], 100, 20, 74, 3, (0x7C, 0xC4, 0xE8))
    c.text_ascii(56, 104, "28", "2412", FG)
    c.text_ascii(92, 116, "C", "1206", MUTED)
    c.image("assets/icons/weather/partly.png", 136, 92, 2)
    c.text_cjk_center(150, "多云", MUTED)


def card_qr(c):
    """二维码：168x168 居中，四周留白"""
    c.fill_rect(36, 36, 168, 168, (0xFF, 0xFF, 0xFF))
    c.image("assets/icons/card/card_qr.png", 48, 48, 3)
    c.text_cjk_center(212, "微信扫码", MUTED)


def card_woodfish(c):
    """木鱼：图形 + 功德计数"""
    c.image("assets/bitmaps/woodfish.png", 72, 54)
    c.text_cjk(84, 162, "功德", FG)
    c.text_ascii(120, 164, "1024", "1608", ACCENT)
    c.text_center(196, "单击 +1", "1206", MUTED)


def card_wheel(c):
    """转盘：环形分段 + 指针"""
    cols = [(0xFF, 0x6B, 0x6B), (0xFF, 0xC2, 0x4B), (0x4A, 0xDE, 0x80),
            (0x60, 0xA5, 0xFA), (0xF4, 0x72, 0xB6)]
    names = ["火锅", "鸡腿", "再来", "睡觉", "摸鱼"]
    n = len(cols)
    for k in range(n):
        a0 = -90 + 360.0 * k / n + 2
        a1 = -90 + 360.0 * (k + 1) / n - 2
        steps = int((a1 - a0) / 0.8) + 1
        for s in range(steps + 1):
            deg = a0 + (a1 - a0) * s / steps
            rad = math.radians(deg)
            x = CENTER[0] + 78 * math.cos(rad)
            y = CENTER[1] + 78 * math.sin(rad)
            c.blend(int(x), int(y), cols[k])
            c.blend(int(x), int(y) + 1, cols[k])
            c.blend(int(x), int(y) - 1, cols[k])
    c.fill_circle(CENTER[0], CENTER[1], 26, (0x1A, 0x1F, 0x28))
    c.fill_circle(CENTER[0], CENTER[1], 8, (0x3A, 0x42, 0x52))
    # 指针
    c.line(CENTER[0], CENTER[1], CENTER[0], CENTER[1] - 78, FG, 255, 3)
    c.fill_rect(CENTER[0] - 4, CENTER[1] - 86, 8, 8, ACCENT)
    for k, nm in enumerate(names):
        deg = -90 + 360.0 * (k + 0.5) / n
        rad = math.radians(deg)
        x = CENTER[0] + 52 * math.cos(rad) - len(nm) * 8
        y = CENTER[1] + 52 * math.sin(rad) - 8
        c.text_cjk(x, y, nm, FG)
    c.text_center(196, "单击 转动", "1206", MUTED)


def card_lamp(c):
    """氛围灯：全屏暖色（呼吸感用径向渐变示意）"""
    for j in range(H):
        for i in range(W):
            d = math.hypot(i - CENTER[0], j - CENTER[1]) / (W / 2.0)
            k = max(0.0, 1.0 - d)
            r = int(0xFF * (0.75 + 0.25 * k))
            g = int(0xB0 * (0.7 + 0.3 * k))
            b = int(0x50 * (0.6 + 0.4 * k))
            c.blend(i, j, (r, g, b))
    c.text_center(196, "呼吸", "1608", (0x2A, 0x1C, 0x04))


def card_remote(c):
    """遥控器：遥控器图形 + 4 个键位图标，当前选中的高亮框"""
    c.image("assets/icons/card/card_remote.png", 72, 52, 2)
    keys = ["key_camera", "key_page", "key_vol_up", "key_vol_down"]
    x = 32
    for i, k in enumerate(keys):
        c.image("assets/icons/key/%s.png" % k, x, 162, 1)
        if i == 0:   # 默认选中第一个（相机）—— 与固件一致：当前键有高亮框
            c.rect_outline(x - 2, 160, 28, 28, ACCENT)
        x += 48
    c.text_cjk_center(196, "已连接", MUTED)



def card_notify(c):
    """通知歌词：中轴带滚动文本"""
    c.fill_rect(0, 90, W, 60, (0x18, 0x1D, 0x26))
    c.text_cjk(14, 108, "今天也要好好吃饭呀", FG)
    c.text_cjk(14, 128, "晚安", MUTED)
    c.text_center(196, "中轴滚动带", "1206", MUTED)


def card_timer(c):
    """倒计时：环形进度 + 大数字"""
    c.ring(CENTER[0], CENTER[1], 96, 3, (0x3A, 0x42, 0x52))
    c.arc(CENTER[0], CENTER[1], 96, -90, -90 + 360 * 0.62, 3, ACCENT)
    c.text_center(96, "24:59", "3216", FG)
    c.text_cjk_center(146, "专注中", MUTED)
    c.text_center(170, "25 min", "1206", MUTED)


def card_calendar(c):
    """日历农历节气：大日期 + 农历 + 节气 + 星期（真值，与固件同源 lunar_ref）"""
    import datetime
    now = datetime.datetime.combine(datetime.date.today(), datetime.time())
    lmonth, lday, isleap, lname, ldayname = lunar_ref.to_lunar(now)
    term, next_term, left = lunar_ref.current_term(now)

    c.text_cjk_center(52, "%d月" % now.month, MUTED)
    c.text_center(74, "%d" % now.day, "3216", FG)
    c.text_cjk_center(118, ("闰" if isleap else "") + lname + ldayname, ACCENT)
    if term:
        c.text_cjk_center(144, term, MUTED)
    else:
        c.text_cjk_center(144, "距%s %d天" % (next_term, left), MUTED)
    wd = ["周日", "周一", "周二", "周三", "周四", "周五", "周六"]
    c.text_cjk_center(170, wd[now.weekday()], MUTED)




def card_menu(c):
    """功能选择菜单（选项卡）：横向滚轮 + 图标在上卡名在下 + 光标 + 序号"""
    # 底：当前正在显示的卡片（时钟）作为背景
    card_clock(c)
    # 半透明底板（压得住底图文字）
    for j in range(40, 196):
        for i in range(0, W):
            c.blend(i, j, (0x0A, 0x0C, 0x11), 255)
    # 光标三角：**在上方**（尖朝下，指着当前项）
    c.image("assets/icons/ui/ui_cursor.png", 108, 44, 1)
    # 三个可见项：上一项 / 当前项 / 下一项（图标 48px，横向滚轮）
    items = [("card_weather", "天气"), ("card_qr", "扫码"), ("card_woodfish", "木鱼")]
    xs = [16, 96, 176]
    for (icon, label), x in zip(items, xs):
        c.image("assets/icons/card/%s.png" % icon, x, 74, 1)
        # CJK 16x16 每个字 17px 宽，居中要按 17 算
        c.text_cjk(x + 24 - len(label) * 17 // 2, 130, label, FG)
    # 左右提示箭头
    c.image("assets/icons/ui/ui_arrow_left.png", 0, 92, 1)
    c.image("assets/icons/ui/ui_arrow_right.png", 216, 92, 1)
    # 序号
    c.text_center(198, "3/11", "1206", MUTED)


CARDS = [
    (0, "gallery", card_gallery), (1, "clock", card_clock), (2, "weather", card_weather),
    (3, "qr", card_qr), (4, "woodfish", card_woodfish), (5, "wheel", card_wheel),
    (6, "lamp", card_lamp), (7, "remote", card_remote), (8, "notify", card_notify),
    (9, "timer", card_timer), (10, "calendar", card_calendar), (11, "menu", card_menu),
]


def check_charset():
    """自检：构图里会显示的汉字是否都在字库子集里。

    缺字的后果不是报错，而是**渲染成半个字或空白**（今天已栽两次：
    一句中文只显示一半、一个字直接消失）。所以渲染前先查一遍。

    做法：逐行扫，剔除三引号文档字符串与 # 注释，只取单行双引号字符串字面量。
    """
    src = io.open("firmware/tools/mock_cards.py", encoding="utf-8").read()
    _a = src.index("# ===================== 各卡构图")
    _b = src.index("def check_charset():")
    body = src[_a:_b]   # 只扫构图区，别把自己的提示语也算进来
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
    missing = sorted(c for c in used if ord(c) not in CJK)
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
        r, c = divmod(idx, cols)
        ox = gap + c * (W + gap)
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
