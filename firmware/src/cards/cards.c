/* 11 张卡的实现 —— 严格照着 docs/preview/cards_mock.png（2026-12-17 评审通过） */
#include "cards.h"
#include "gfx/gfx.h"
#include "hal/board.h"
#include "hal/gc9a01.h"
#include "cal/cal.h"
#include "ble/hid.h"
#include "gfx/jpg_draw.h"
#include "store/photo_store.h"
#include "app/app.h"

#include <esp_timer.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

app_state_t g_state = {
    .weather_code = 2,      /* 多云 */
    .temp_c = 28,
    .is_day = 1,
    .moon_phase = 85,
    .text = "",
    .lamp_effect = 1,      /* 呼吸 */
    .lamp_color = 0xFFC24B,
    .lamp_brightness = 80,
    .gallery_interval = 15,
    .timer_total = 25 * 60,
    .timer_left = 25 * 60,
    .timer_running = 0,
    .merit = 1024,
    .city = "",
};

static uint32_t s_merit_at = 0;     /* 木鱼回弹动画 */
static uint32_t s_wheel_at = 0;     /* 转盘旋转 */
static int      s_wheel_idx = 0;
static uint32_t s_gallery_at = 0;
static int      s_photo_idx = 0;
static uint32_t s_last_tick = 0;

/* 天气码 -> 素材名 */
static const char *weather_asset(int code)
{
    switch (code) {
        case 0: case 1: return "weather_clear";
        case 2: return "weather_partly";
        case 3: return "weather_overcast";
        case 45: case 48: return "weather_fog";
        case 51: case 53: case 55: case 56: case 57: return "weather_drizzle";
        case 61: return "weather_rain_light";
        case 63: return "weather_rain_mid";
        case 65: return "weather_rain_heavy";
        case 66: case 67: return "weather_freezing";
        case 71: case 77: return "weather_snow_light";
        case 73: return "weather_snow_mid";
        case 75: case 86: return "weather_snow_heavy";
        case 80: case 81: case 82: return "weather_showers";
        case 85: return "weather_snow_showers";
        default: return "weather_thunder";
    }
}

/* ---------------- 0 图库 ---------------- */
static int s_gallery_drawn = -1;   /* 帧缓冲里当前放着哪张照片；-1=没有缓存 */

static void gallery_render(void)
{
    /* 照片在 App 端已裁成圆形 -> 设备上铺满整个圆屏 */
    int n = photo_count();
    if (n > 0) {
        int idx = s_photo_idx % n;
        const char *name = photo_name(idx);
        if (name && jpg_draw_file(name) == 0) { s_gallery_drawn = idx; return; }
    }
    s_gallery_drawn = -1;
    /* 还没有照片：用卡片图标占位 */
    gfx_draw_res("card_gallery", 24, 24, 4);
    gfx_text_ascii_center(214, "JPG 240x240", &font_6x12, gfx_pal_muted());
}
static void gallery_tick(uint32_t now)
{
    uint32_t iv = (uint32_t)(g_state.gallery_interval > 0 ? g_state.gallery_interval : 15) * 1000;
    if (now - s_gallery_at >= iv) {
        s_gallery_at = now;
        int n = photo_count();
        if (n > 0) s_photo_idx = (s_photo_idx + 1) % n;
    }
}
static void gallery_click(void) {
    s_gallery_at = 0;
    int n = photo_count();
    if (n > 0) s_photo_idx = (s_photo_idx + 1) % n;
}

/* ---------------- 1 时钟 ---------------- */
static void clock_render(void)
{
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char buf[40];
    snprintf(buf, sizeof(buf), "%02d:%02d", tmv.tm_hour, tmv.tm_min);

    gfx_arc(120, 120, 100, 200, 340, 3, gfx_pal_line());
    int mins = tmv.tm_hour * 60 + tmv.tm_min;
    gfx_arc(120, 120, 100, 200, 200 + (int)(140.0 * mins / 720.0), 3, gfx_pal_accent());

    gfx_text_ascii_center(96, buf, &font_16x32, gfx_pal_fg());

    const char *wd[] = { "日", "一", "二", "三", "四", "五", "六" };
    char d[40];
    snprintf(d, sizeof(d), "%d月%d日", tmv.tm_mon + 1, tmv.tm_mday);
    gfx_text_cjk_center(146, d, gfx_pal_muted());
    gfx_text_cjk_center(170, wd[tmv.tm_wday % 7], gfx_pal_muted());
}

/* WMO 天气码 -> 中文描述 */
static const char *weather_text(int code)
{
    switch (code) {
        case 0: case 1: return "晴";
        case 2: return "多云";
        case 3: return "阴";
        case 45: case 48: return "雾";
        case 51: case 53: case 55: case 56: case 57: return "毛毛雨";
        case 61: case 80: return "小雨";
        case 63: case 81: return "中雨";
        case 65: case 82: return "大雨";
        case 66: case 67: return "冻雨";
        case 71: case 73: case 75: case 77: return "雪";
        case 85: case 86: return "阵雪";
        case 95: case 96: case 99: return "雷暴";
        default: return "多云";
    }
}

/* ---------------- 2 天气与日昼月相 ---------------- */
static void weather_render(void)
{
    gfx_arc(120, 120, 100, 200, 340, 3, gfx_pal_line());
    gfx_arc(120, 120, 100, 200, 262, 3, gfx_pal_accent());
    gfx_arc(120, 120, 100, 20, 160, 3, gfx_pal_line());
    gfx_arc(120, 120, 100, 20, 74, 3, gfx_color(0x7C, 0xC4, 0xE8));

    char buf[8];
    snprintf(buf, sizeof(buf), "%d", g_state.temp_c);
    gfx_text_ascii(56, 104, buf, &font_12x24, gfx_pal_fg());
    gfx_draw_res(g_state.is_day ? weather_asset(g_state.weather_code) : "weather_clear_night",
                 136, 92, 2);
    gfx_text_cjk_center(150, weather_text(g_state.weather_code), gfx_pal_muted());
}

/* ---------------- 3 微信二维码 ---------------- */
static void qr_render(void)
{
    gfx_fill_rect(36, 36, 168, 168, gfx_color(0xFF, 0xFF, 0xFF));
    gfx_draw_res("card_qr", 48, 48, 3);
    gfx_text_cjk_center(212, "微信扫码", gfx_pal_muted());
}

/* ---------------- 4 电子木鱼 ---------------- */
static void woodfish_render(void)
{
    int pct = 100;
    if (s_merit_at) {
        uint32_t dt = (uint32_t)(esp_timer_get_time() / 1000) - s_merit_at;
        if (dt < 120) {
            pct = 92 + (int)(dt * 8 / 120);   /* 92% -> 100% 回弹 */
        }
    }
    gfx_draw_res_scaled("bitmap_woodfish", 120, 102, pct);
    gfx_text_cjk(84, 162, "功德", gfx_pal_fg());
    char m[40];
    snprintf(m, sizeof(m), "%d", g_state.merit);
    gfx_text_ascii(120, 164, m, &font_8x16, gfx_pal_accent());
}
static void woodfish_click(void)
{
    g_state.merit++;
    s_merit_at = (uint32_t)(esp_timer_get_time() / 1000);
}

/* ---------------- 5 动态转盘 ---------------- */
static char wheel_names[8][24] = { "火锅", "鸡腿", "再来", "睡觉", "摸鱼" };
static int wheel_count = 5;
#define WHEEL_MAX 8
static void wheel_render(void)
{
    for (int k = 0; k < wheel_count; k++) {
        uint16_t c;
        switch (k) {
            case 0: c = gfx_color(0xFF, 0x6B, 0x6B); break;
            case 1: c = gfx_color(0xFF, 0xC2, 0x4B); break;
            case 2: c = gfx_color(0x4A, 0xDE, 0x80); break;
            case 3: c = gfx_color(0x60, 0xA5, 0xFA); break;
            default: c = gfx_color(0xF4, 0x72, 0xB6); break;
        }
        float a0 = -90.0f + 360.0f * k / wheel_count + 2.0f;
        float a1 = -90.0f + 360.0f * (k + 1) / wheel_count - 2.0f;
        for (float deg = a0; deg <= a1; deg += 0.8f) {
            float rad = deg * 0.0174532925f;
            int x = 120 + (int)(78 * cosf(rad));
            int y = 120 + (int)(78 * sinf(rad));
            gfx_pixel(x, y, c);
            gfx_pixel(x, y + 1, c);
            gfx_pixel(x, y - 1, c);
        }
    }
    gfx_fill_circle(120, 120, 26, gfx_color(0x1A, 0x1F, 0x28));
    gfx_fill_circle(120, 120, 8, gfx_color(0x3A, 0x42, 0x52));
    gfx_line(120, 120, 120, 42, gfx_pal_fg(), 3);
    gfx_fill_rect(116, 34, 8, 8, gfx_pal_accent());

    for (int k = 0; k < wheel_count; k++) {
        float deg = -90.0f + 360.0f * (k + 0.5f) / wheel_count;
        float rad = deg * 0.0174532925f;
        int cx = 120 + (int)(52 * cosf(rad));
        int cy = 120 + (int)(52 * sinf(rad));
        int w = gfx_text_cjk_width(wheel_names[k]);
        gfx_text_cjk(cx - w / 2, cy - 8, wheel_names[k], gfx_pal_fg());
    }
    gfx_text_ascii_center(196, "CLICK SPIN", &font_6x12, gfx_pal_muted());
}
static void wheel_click(void)
{
    s_wheel_idx = (s_wheel_idx + 3) % (wheel_count > 0 ? wheel_count : 1);   /* 随机感：位移 2 或 3 */
    s_wheel_at = (uint32_t)(esp_timer_get_time() / 1000);
}

/* ---------------- 6 氛围灯 ---------------- */
static void lamp_render(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t t = now * 1000;
    int r = (g_state.lamp_color >> 16) & 0xFF;
    int g = (g_state.lamp_color >> 8) & 0xFF;
    int b = g_state.lamp_color & 0xFF;
    int bright = g_state.lamp_brightness;

    switch (g_state.lamp_effect) {
        case 0:   /* solid */
            break;
        case 1: { /* breath */
            int k = (int)(50 + 50 * sinf(t * 0.003f));
            bright = bright * k / 100;
            break;
        }
        case 2: { /* marquee */
            int off = (int)((t / 40) % 240);
            for (int y = 0; y < GFX_H; y++) {
                for (int x = 0; x < GFX_W; x++) {
                    int v = ((x + off) / 30) % 2 ? bright : bright / 4;
                    uint16_t c = gfx_color((uint8_t)(r * v / 100), (uint8_t)(g * v / 100), (uint8_t)(b * v / 100));
                    gfx_pixel(x, y, c);
                }
            }
            gfx_text_ascii_center(196, "MARQUEE", &font_8x16, gfx_color(0x2A, 0x1C, 0x04));
            return;
        }
        case 3: { /* gradient */
            int k = (int)(50 + 50 * sinf(t * 0.001f));
            r = r * k / 100;
            g = g * (100 - k) / 100;
            bright = 100;
            break;
        }
        case 4: { /* rainbow */
            int h = (int)((t / 30) % 360);
            int k = (h < 60) ? h : (h < 120 ? 120 - h : (h < 180 ? h - 120 : (h < 240 ? 240 - h : h - 240)));
            r = 255; g = (uint8_t)(k * 4); b = 0;
            if (h >= 180) { r = 0; b = (uint8_t)(k * 4); }
            bright = 100;
            break;
        }
        default: { /* pulse */
            int k = (t / 250) % 2 ? 100 : 30;
            bright = bright * k / 100;
            break;
        }
    }
    uint16_t c = gfx_color((uint8_t)(r * bright / 100), (uint8_t)(g * bright / 100), (uint8_t)(b * bright / 100));
    for (int y = 0; y < GFX_H; y++) {
        for (int x = 0; x < GFX_W; x++) {
            gfx_pixel(x, y, c);
        }
    }
    gfx_text_ascii_center(196, "BREATH", &font_8x16, gfx_color(0x2A, 0x1C, 0x04));
}
static void lamp_click(void)
{
    g_state.lamp_effect = (g_state.lamp_effect + 1) % 6;
}

/* ---------------- 7 BLE HID 遥控器 ---------------- */
/* 遥控器：4 个键位图标，当前选中的高亮描边 */
static const char *REMOTE_KEYS[HID_KEY_COUNT] = {
    "key_vol_up", "key_vol_down", "key_page", "key_page", "key_camera"
};

static void remote_render(void)
{
    gfx_draw_res("card_remote", 72, 52, 2);
    int x = 20;
    for (int i = 0; i < HID_KEY_COUNT; i++) {
        gfx_draw_res(REMOTE_KEYS[i], x, 162, 1);
        if (i == g_state.hid_key) {
            /* 选中：画一圈高亮框 */
            gfx_draw_rect_outline(x - 2, 160, 28, 28, gfx_pal_accent());
        }
        x += 44;
    }
    if (hid_ready()) {
        gfx_text_cjk_center(196, "已连接", gfx_pal_muted());
    } else {
        gfx_text_cjk_center(196, "未配对", gfx_pal_muted());
    }
}

/* 单击：把当前选中的键发出去（HID 报告 -> 手机） */
static void remote_click(void)
{
    if (g_state.hid_key < 0 || g_state.hid_key >= HID_KEY_COUNT) g_state.hid_key = 0;
    hid_send_key((hid_key_t)g_state.hid_key);
}

/* 双击：切换选中的键 */
static void remote_dbl(void)
{
    g_state.hid_key = (g_state.hid_key + 1) % HID_KEY_COUNT;
}

/* ---------------- 8 通知 / 歌词 ---------------- */
static void notify_render(void)
{
    gfx_fill_rect(0, 90, GFX_W, 60, gfx_color(0x18, 0x1D, 0x26));
    if (g_state.text[0]) {
        gfx_text_cjk(14, 108, g_state.text, gfx_pal_fg());
    } else {
        gfx_text_cjk(14, 108, "暂无通知", gfx_pal_muted());
    }
    gfx_text_ascii_center(196, "SCROLL BAND", &font_6x12, gfx_pal_muted());
}

/* ---------------- 9 倒计时 / 番茄钟 ---------------- */
static void timer_render(void)
{
    int left = g_state.timer_left;
    int total = g_state.timer_total > 0 ? g_state.timer_total : 1;
    gfx_ring(120, 120, 96, 3, gfx_pal_line());
    int deg = (int)(-90 + 360.0 * (total - left) / total);
    if (deg > -90) gfx_arc(120, 120, 96, -90, deg, 3, gfx_pal_accent());

    char buf[40];
    snprintf(buf, sizeof(buf), "%02d:%02d", left / 60, left % 60);
    gfx_text_ascii_center(96, buf, &font_16x32, gfx_pal_fg());
    gfx_text_cjk_center(146, g_state.timer_running ? "进行中" : "待开始", gfx_pal_muted());
    char m[40];
    snprintf(m, sizeof(m), "%d min", total / 60);
    gfx_text_ascii_center(170, m, &font_6x12, gfx_pal_muted());
}
static void timer_click(void)
{
    g_state.timer_running = !g_state.timer_running;
    s_last_tick = (uint32_t)(esp_timer_get_time() / 1000);
}
static void timer_tick(uint32_t now)
{
    if (!g_state.timer_running) {
        s_last_tick = now;
        return;
    }
    if (now - s_last_tick >= 1000) {
        s_last_tick += 1000;
        if (g_state.timer_left > 0) g_state.timer_left--;
        if (g_state.timer_left == 0) g_state.timer_running = 0;
    }
}

/* ---------------- 10 日历 / 农历 / 节气 ---------------- */
static void calendar_render(void)
{
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    int yy = tmv.tm_year + 1900;

    /* 公历 */
    char mon[40];
    snprintf(mon, sizeof(mon), "%d月", tmv.tm_mon + 1);
    gfx_text_cjk_center(52, mon, gfx_pal_muted());
    char day[40];
    snprintf(day, sizeof(day), "%d", tmv.tm_mday);
    gfx_text_ascii_center(74, day, &font_16x32, gfx_pal_fg());

    /* 农历（本地查表 1900..2100） */
    cal_lunar_t lun;
    if (cal_to_lunar(yy, tmv.tm_mon + 1, tmv.tm_mday, &lun) == 0) {
        char ltext[24];
        snprintf(ltext, sizeof(ltext), "%s%s%s", lun.leap ? "闰" : "", lun.name, lun.day_name);
        gfx_text_cjk_center(118, ltext, gfx_pal_accent());
    }

    /* 节气（寿星公式，误差 ±1 天） */
    int tidx = -1, tnext = 0, tleft = 0;
    cal_current_term(yy, tmv.tm_mon + 1, tmv.tm_mday, &tidx, &tnext, &tleft);
    if (tidx >= 0) {
        gfx_text_cjk_center(144, cal_term_name(tidx), gfx_pal_muted());
    } else {
        char t[24];
        snprintf(t, sizeof(t), "距%s %d天", cal_term_name(tnext), tleft);
        gfx_text_cjk_center(144, t, gfx_pal_muted());
    }

    /* 星期 */
    static const char *wd[7] = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" };
    gfx_text_cjk_center(170, wd[cal_weekday(yy, tmv.tm_mon + 1, tmv.tm_mday)], gfx_pal_muted());
}


/* ---------------- 卡片表 ---------------- */

const card_t g_cards[CARD_COUNT] = {
    { gallery_render, gallery_tick, gallery_click, NULL },
    { clock_render,  NULL,        NULL,         NULL },
    { weather_render, NULL,       NULL,         NULL },
    { qr_render,    NULL,        NULL,         NULL },
    { woodfish_render, NULL,     woodfish_click, NULL },
    { wheel_render, NULL,        wheel_click,  NULL },
    { lamp_render,  NULL,        lamp_click,   NULL },
    { remote_render,NULL,        remote_click, remote_dbl },
    { notify_render,NULL,        NULL,         NULL },
    { timer_render, timer_tick,  timer_click,  NULL },
    { calendar_render, NULL,     NULL,         NULL },
};

/* ---------------- 菜单（覆盖层） ---------------- */
static int s_menu_open = 0;
static const char *menu_labels[CARD_COUNT] = {
    "图库", "时钟", "天气月相", "二维码", "木鱼",
    "转盘", "氛围灯", "遥控器", "通知歌词", "倒计时", "日历",
};

void menu_open(void) { s_menu_open = 1; }
void menu_close(void) { s_menu_open = 0; }
int menu_is_open(void) { return s_menu_open; }

void menu_render(const int *ids, int count, int sel)
{
    if (!s_menu_open) return;
    /* 底板 */
    gfx_fill_rect(0, 40, GFX_W, 156, gfx_color(0x0A, 0x0C, 0x11));
    /* 光标三角在当前项上方（尖朝下指着它） */
    /* 当前项图标在 x=96..144（中心 120），光标三角 24px 宽 -> 中心对齐 */
    gfx_draw_res("ui_cursor", 120 - 12, 44, 1);

    /* 三个可见项：上一项 / 当前项 / 下一项 */
    int idx[3] = { sel - 1, sel, sel + 1 };
    int xs[3] = { 16, 96, 176 };
    const char *icons[CARD_COUNT] = {
        "card_gallery", "card_clock", "card_weather", "card_qr", "card_woodfish",
        "card_wheel", "card_lamp", "card_remote", "card_notify", "card_timer", "card_calendar",
    };
    for (int k = 0; k < 3; k++) {
        int pos = idx[k];
        if (pos < 0) pos += count;
        if (pos >= count) pos -= count;
        if (pos < 0 || pos >= count) continue;
        int id = ids[pos];
        if (id < 0 || id >= CARD_COUNT) continue;
        gfx_draw_res(icons[id], xs[k], 74, 1);
        int w = gfx_text_cjk_width(menu_labels[id]);
        gfx_text_cjk(xs[k] + 24 - w / 2, 130, menu_labels[id], gfx_pal_fg());
    }
    /* 左右提示箭头 */
    gfx_draw_res("ui_arrow_left", 0, 92, 1);
    gfx_draw_res("ui_arrow_right", 216, 92, 1);
    /* 序号 */
    char pos[40];
    snprintf(pos, sizeof(pos), "%d/%d", sel + 1, count);
    gfx_text_ascii_center(198, pos, &font_6x12, gfx_pal_muted());
}


/* 从 JSON 数组里取转盘选项（形如 ["火锅","鸡腿",...]） */
void cards_set_wheel_json(const char *json)
{
    const char *p = strchr(json, '[');
    if (!p) return;
    p++;
    int n = 0;
    while (*p && n < WHEEL_MAX) {
        while (*p == ' ' || *p == ',') p++;
        if (*p != '"') break;
        p++;
        int i = 0;
        while (*p && *p != '"' && i < (int)sizeof(wheel_names[n]) - 1) {
            wheel_names[n][i++] = *p++;
        }
        /* 不要把一个汉字的 UTF-8 三字节截断在中间 */
        while (i > 0 && ((unsigned char)wheel_names[n][i - 1] & 0xC0) == 0x80) i--;
        wheel_names[n][i] = 0;
        while (*p && *p != '"') p++;
        if (*p == '"') p++;
        n++;
    }
    if (n > 0) wheel_count = n;
}

void cards_init(void)
{
    s_gallery_at = esp_timer_get_time() / 1000;
    s_last_tick = s_gallery_at;
    s_gallery_drawn = -1;
}

void cards_tick(uint32_t now_ms)
{
    for (int i = 0; i < CARD_COUNT; i++) {
        if (g_cards[i].tick) g_cards[i].tick(now_ms);
    }
}

void cards_invalidate(void)
{
    s_gallery_drawn = -1;
}

/* 启用掩码 -> 卡片 id 列表（App 的「循环池」）；全关时回退为全部 */
int cards_enabled(int *ids, int max)
{
    int mask = app_enabled_mask();
    int n = 0;
    for (int i = 0; i < CARD_COUNT && n < max; i++) {
        if (mask & (1 << i)) ids[n++] = i;
    }
    if (n == 0) {
        for (int i = 0; i < CARD_COUNT && n < max; i++) ids[n++] = i;
    }
    return n;
}

void cards_render(int card_id)
{
    if (card_id < 0 || card_id >= CARD_COUNT) return;
    if (card_id == 0 && s_gallery_drawn >= 0) {
        int n = photo_count();
        if (n > 0 && s_gallery_drawn == (s_photo_idx % n)) return;  /* 帧缓冲还是这张图，别重解 */
    }
    s_gallery_drawn = -1;
    gfx_clear(COL_BG);
    g_cards[card_id].render();
}
