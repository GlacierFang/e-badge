/* 10 张卡的实现 —— 严格照着 docs/preview/cards_mock.png（2026-12-17 评审通过） */
#include "cards.h"
#include "gfx/gfx.h"
#include "hal/board.h"
#include "hal/gc9a01.h"
#include "cal/cal.h"
#include "gfx/jpg_draw.h"
#include "store/photo_store.h"
#include "ble/ble.h"

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <esp_timer.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

app_state_t g_state = {
    .weather_code = 2,      /* 多云 */
    .temp_c = 28,
    .weather_valid = 0,     /* 没收到 App 数据前不显示任何天气内容 */
    .is_day = 1,
    .moon_phase = 85,
    .lamp_effect = 1,      /* 呼吸 */
    .lamp_color = 0xFFC24B,
    .lamp_brightness = 80,
    .gallery_interval = 15,
    .timer_total = 25 * 60,
    .timer_left = 25 * 60,
    .timer_running = 0,
    .merit = 0,
    .city = "",
};

static uint32_t s_merit_at = 0;     /* 木鱼回弹动画 */
static uint32_t s_gallery_at = 0;
static int      s_photo_idx = 0;
static uint32_t s_last_tick = 0;

/* ---------------- 共享卡面骨架（2026-12-21 视觉升级定稿） ----------------
 * 外环 r=100 / 线宽 3 / 底色 line / 进度弧 accent / 起点统一 -90 度顺时针
 * 三条基线：大字 16x32 @ y=96 · 次行 16x16 @ y=146 · 末行 16x16 @ y=170
 * accent 只表示「这一张唯一的焦点」，其余一律 fg / muted。 */
#define CARD_RING_R 100
#define CARD_BIG_Y   96
#define CARD_MID_Y   146
#define CARD_LOW_Y   170

static void card_ring(void)
{
    gfx_ring(120, 120, CARD_RING_R, 3, gfx_pal_line());
}

/* 进度弧：从 12 点方向（-90 度）顺时针走 deg 度 */
static void card_progress(int deg)
{
    if (deg <= 0) return;
    if (deg > 360) deg = 360;
    gfx_arc(120, 120, CARD_RING_R, -90, -90 + deg, 3, gfx_pal_accent());
}

/* 大字（唯一带浮雕的字号） */
static void card_big(int y, const char *s)
{
    gfx_text_ascii_center_emboss(y, s, &font_16x32, gfx_pal_fg(), gfx_pal_shadow());
}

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
static int s_gallery_failed = -1;  /* 解码失败的那一张；防止每帧重试刷屏 */

static void gallery_render(void)
{
    /* 照片在 App 端已裁成圆形 -> 设备上铺满整个圆屏 */
    int n = photo_count();
    if (n > 0) {
        int idx = s_photo_idx % n;
        const char *name = photo_name(idx);
        if (name && jpg_draw_file(name) == 0) {
            s_gallery_drawn = idx;
            s_gallery_failed = -1;
            return;
        }
        /* 有图但解不出来：明确说「解码失败」，别显示「还没有照片」误导 */
        s_gallery_failed = idx;
        gfx_draw_res("card_gallery", 96, 60, 1);
        gfx_text_cjk_center(CARD_MID_Y, "图片无法显示", gfx_pal_fg());
        gfx_text_cjk_center(CARD_LOW_Y, "重新上传试试", gfx_pal_muted());
        s_gallery_drawn = -1;
        return;
    }
    s_gallery_drawn = -1;
    /* 还没有照片：正经占位页 */
    gfx_draw_res("card_gallery", 96, 60, 1);
    gfx_text_cjk_center(CARD_MID_Y, "还没有照片", gfx_pal_fg());
    gfx_text_cjk_center(CARD_LOW_Y, "用 App 上传", gfx_pal_muted());
}
static void gallery_tick(uint32_t now)
{
    uint32_t iv = (uint32_t)(g_state.gallery_interval > 0 ? g_state.gallery_interval : 15) * 1000;
    if ((int32_t)(now - s_gallery_at) < 0) { s_gallery_at = now; return; }  /* 基准超前/回绕先对齐 */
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

    card_ring();
    int mins = tmv.tm_hour * 60 + tmv.tm_min;
    card_progress((int)(360.0 * mins / 1440.0));   /* 一天的进度 */

    /* 秒刻度：r=92 上的 60 个点，每秒跳一格，当前秒用 accent */
    for (int s = 0; s < 60; s++) {
        double rad = (s * 6.0 - 90.0) * 0.0174532925;
        int x = 120 + (int)(92.0 * cos(rad));
        int y = 120 + (int)(92.0 * sin(rad));
        gfx_fill_circle(x, y, 1, (s == tmv.tm_sec) ? gfx_pal_accent() : gfx_pal_line());
    }

    card_big(CARD_BIG_Y, buf);

    const char *wd[] = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" };
    char d[40];
    snprintf(d, sizeof(d), "%d月%d日", tmv.tm_mon + 1, tmv.tm_mday);
    gfx_text_cjk_center(CARD_MID_Y, d, gfx_pal_muted());
    gfx_text_cjk_center(CARD_LOW_Y, wd[tmv.tm_wday % 7], gfx_pal_muted());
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
/* 月相渲染：把像素当成球面上可见的一点，按法线与光线的夹角判断亮暗。
 * f = 被照亮的比例（0=新月 0.5=满月 1=新月），App 发的是这个比例。
 * 公式：法线 N=(X,Y,Z)，光方向 L=(sin a, 0, cos a)，其中 cos a = 2f-1；
 * 点被照亮 <=> N·L > 0。 */
static void moon_render(int cx, int cy, int r, int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    double f = pct / 100.0;
    double ca = 2.0 * f - 1.0;          /* cos a */
    double sa = sqrt(1.0 - ca * ca);    /* sin a（f=0 或 1 时为 0） */
    uint16_t lit = gfx_pal_fg();     /* 亮面 */
    uint16_t dark = gfx_pal_bg();    /* 暗面（跟背景一个调子） */
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            double X = (double)x / r, Y = (double)y / r;
            double d2 = X * X + Y * Y;
            if (d2 > 1.0) continue;
            double Z = sqrt(1.0 - d2);
            double nd = X * sa + Z * ca;   /* N·L */
            gfx_pixel(cx + x, cy + y, nd > 0 ? lit : dark);
        }
    }
}

static void weather_render(void)
{
    card_ring();

    /* 天气图标挪到顶部（缩到 150%，避开外环） */
    gfx_draw_res_scaled(g_state.is_day ? weather_asset(g_state.weather_code)
                                        : "weather_clear_night",
                         120, 54, 150);

    if (!g_state.weather_valid) {
        /* 没收到 App 数据：不编假数据 */
        card_big(CARD_BIG_Y, "--");
        gfx_text_cjk_center(CARD_MID_Y, "未同步", gfx_pal_muted());
        return;
    }

    /* 月相进度（accent：这张卡唯一的焦点） */
    card_progress(g_state.moon_phase * 360 / 100);

    char buf[8];
    snprintf(buf, sizeof(buf), "%d", g_state.temp_c);
    /* 大字温度 + 小号单位（字库里没有 °C，度号用手绘小空心圆） */
    {
        int nw = (int)strlen(buf) * 17 - 1;   /* 16x32 每字宽 17 */
        int uw = 16;                          /* 度号环 5 + 间距 3 + C 8 */
        int x0 = (GFX_W - (nw + 6 + uw)) / 2;
        gfx_text_ascii_emboss(x0, CARD_BIG_Y, buf, &font_16x32,
                              gfx_pal_fg(), gfx_pal_shadow());
        int dx = x0 + nw + 6;
        gfx_ring(dx + 2, CARD_BIG_Y + 8, 2, 1, gfx_pal_fg());
        gfx_text_ascii(dx + 7, CARD_BIG_Y + 16, "C", &font_8x16, gfx_pal_fg());
    }
    gfx_text_cjk_center(CARD_MID_Y, weather_text(g_state.weather_code), gfx_pal_muted());

    /* 末行：月相（小月盘 + 文字，字库里没有实心圆符号） */
    char mp[24];
    snprintf(mp, sizeof(mp), "月相 %d%%", g_state.moon_phase);
    int mw = gfx_text_cjk_width(mp);
    int mx = (GFX_W - (mw + 24)) / 2;
    moon_render(mx + 8, CARD_LOW_Y + 8, 8, g_state.moon_phase);
    gfx_text_cjk(mx + 22, CARD_LOW_Y, mp, gfx_pal_muted());
}

/* ---------------- 3 电子木鱼 ---------------- */
static void woodfish_render(void)
{
    int pct = 100;
    if (s_merit_at) {
        uint32_t dt = (uint32_t)(esp_timer_get_time() / 1000) - s_merit_at;
        if (dt < 120) {
            pct = 92 + (int)(dt * 8 / 120);   /* 92% -> 100% 回弹 */
        }
    }
    /* 图形上移到顶部（缩到 75% 免得压住大字） */
    gfx_draw_res_scaled("bitmap_woodfish", 120, 58, pct * 75 / 100);
    char m[40];
    snprintf(m, sizeof(m), "%d", g_state.merit);
    card_big(CARD_BIG_Y, m);
    gfx_text_cjk_center(CARD_MID_Y, "功德", gfx_pal_muted());
}
/* 木鱼功德：存 NVS（命名空间 ebadge，键 merit），重启不丢 */
static void merit_load(void)
{
    nvs_handle_t h;
    if (nvs_open("ebadge", NVS_READONLY, &h) == ESP_OK) {
        uint32_t v = 0;
        if (nvs_get_u32(h, "merit", &v) == ESP_OK) g_state.merit = (int)v;
        nvs_close(h);
    }
}
static void merit_save(void)
{
    nvs_handle_t h;
    if (nvs_open("ebadge", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u32(h, "merit", (uint32_t)g_state.merit);
        nvs_commit(h);
        nvs_close(h);
    }
}
static void woodfish_click(void)
{
    g_state.merit++;
    merit_save();
    s_merit_at = (uint32_t)(esp_timer_get_time() / 1000);
}

/* ---------------- 4 氛围灯 ----------------
 * 约定（方案 A）：颜色与亮度**只由 App 设**，设备端按键只切效果。
 * 除「彩虹」外的 5 个效果都吃 App 给的颜色；彩虹自己走色相环，不吃颜色。 */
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
            return;
        }
        case 3: { /* gradient */
            int k = (int)(50 + 50 * sinf(t * 0.001f));
            /* 只改亮度，不改色相：颜色由 App 说了算 */
            bright = bright * k / 100;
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
}
static void lamp_click(void)
{
    /* 设备端只切效果，颜色/亮度不动（它们归 App 管） */
    g_state.lamp_effect = (g_state.lamp_effect + 1) % 6;
}

/* ---------------- 9 倒计时 / 番茄钟 ---------------- */
static void timer_render(void)
{
    int left = g_state.timer_left;
    int total = g_state.timer_total > 0 ? g_state.timer_total : 1;
    card_ring();
    card_progress((int)(360.0 * (total - left) / total));

    char buf[40];
    snprintf(buf, sizeof(buf), "%02d:%02d", left / 60, left % 60);
    card_big(CARD_BIG_Y, buf);
    gfx_text_cjk_center(CARD_MID_Y, g_state.timer_running ? "进行中" : "待开始", gfx_pal_muted());
    char m[40];
    snprintf(m, sizeof(m), "共 %d 分钟", total / 60);
    gfx_text_cjk_center(CARD_LOW_Y, m, gfx_pal_muted());
}
static void timer_click(void)
{
    g_state.timer_running = !g_state.timer_running;
    s_last_tick = (uint32_t)(esp_timer_get_time() / 1000);
}
/* 倒计时卡双击 = 退出回菜单（主循环在开菜单前调它）：
 * 把刚才那次单击撤回来 —— 单击只是翻转了 timer_running，翻回去即可。 */
static void timer_dbl(void)
{
    g_state.timer_running = !g_state.timer_running;
    s_last_tick = (uint32_t)(esp_timer_get_time() / 1000);
}

/* 倒计时卡长按：在预设档位里循环（5 -> 25 -> 45 -> 90 -> 5 分钟），不用手机设 */
static void timer_long(void)
{
    static const int preset[4] = { 5, 25, 45, 90 };
    int cur = g_state.timer_total / 60;
    int next = preset[0];
    for (int i = 0; i < 4; i++) {
        if (preset[i] > cur) { next = preset[i]; break; }
    }
    g_state.timer_total = next * 60;
    g_state.timer_left = next * 60;
    g_state.timer_running = 0;
    s_last_tick = (uint32_t)(esp_timer_get_time() / 1000);
    ESP_LOGI("ebadge", "倒计时档位 -> %d 分钟", next);
}
static void timer_tick(uint32_t now)
{
    if (!g_state.timer_running) {
        s_last_tick = now;
        return;
    }
    /* 基准可能比本轮的 now 超前 1~2ms（timer_click 用的是"此刻"的 esp_timer，
     * 而 now 是主循环本轮开头取的，跨过一个毫秒边界就会超前）。
     * 无符号相减会变成巨大的数 -> 后续每轮都判成"过了 1 秒"、倒计时狂掉（5 分钟几十秒跑完）。
     * 所以先用有符号比较钳一次；同时兼顾 32 位回绕。 */
    if ((int32_t)(now - s_last_tick) < 0) {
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

    card_ring();

    /* 节气（寿星公式，误差 ±1 天） */
    int tidx = -1, tnext = 0, tleft = 0;
    cal_current_term(yy, tmv.tm_mon + 1, tmv.tm_mday, &tidx, &tnext, &tleft);

    /* 顶部小字：月份 + 节气（原来 5 行压成 3 行） */
    char top[48];
    if (tidx >= 0) {
        snprintf(top, sizeof(top), "%d月|%s", tmv.tm_mon + 1, cal_term_name(tidx));
    } else {
        snprintf(top, sizeof(top), "%d月|距%s%d天", tmv.tm_mon + 1, cal_term_name(tnext), tleft);
    }
    gfx_text_cjk_center(52, top, gfx_pal_muted());

    /* 大字：日 */
    char day[40];
    snprintf(day, sizeof(day), "%d", tmv.tm_mday);
    card_big(CARD_BIG_Y, day);

    /* 农历（本地查表 1900..2100） */
    cal_lunar_t lun;
    if (cal_to_lunar(yy, tmv.tm_mon + 1, tmv.tm_mday, &lun) == 0) {
        char ltext[24];
        snprintf(ltext, sizeof(ltext), "%s%s%s", lun.leap ? "闰" : "", lun.name, lun.day_name);
        gfx_text_cjk_center(CARD_MID_Y, ltext, gfx_pal_accent());
    }

    /* 星期 */
    static const char *wd[7] = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" };
    gfx_text_cjk_center(CARD_LOW_Y, wd[cal_weekday(yy, tmv.tm_mon + 1, tmv.tm_mday)], gfx_pal_muted());
}


/* ---------------- 9 重置设备（恢复出厂：清配置 + 重启） ---------------- */
static uint32_t s_reset_until = 0;
static void clear_dev_render(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    int armed = (s_reset_until && (int32_t)(s_reset_until - now) > 0);
    gfx_draw_res("ui_check", 96, 72, 2);      /* 48x48，中心在 y=96 */
    if (!armed) {
        gfx_text_cjk_center(CARD_MID_Y, "重置设备", gfx_pal_fg());
        gfx_text_cjk_center(CARD_LOW_Y, "6 秒内再点一次确认", gfx_pal_muted());
    } else {
        gfx_text_cjk_center(CARD_MID_Y, "重置设备", gfx_pal_fg());
        gfx_text_cjk_center(CARD_LOW_Y, "再点一次确认", gfx_pal_accent());
    }
}
static void clear_dev_click(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    if (!(s_reset_until && (int32_t)(s_reset_until - now) > 0)) {
        s_reset_until = now + 6000;      /* 6 秒内再点一次才执行 */
        return;
    }
    s_reset_until = 0;
    ESP_ERROR_CHECK(nvs_flash_erase());  /* 清掉所有配置（图片在 FAT 分区，不受影响） */
    gfx_clear(COL_BG);
    gfx_text_cjk_center(104, "已重置", gfx_pal_fg());
    gfx_text_cjk_center(134, "重启中…", gfx_pal_muted());
    gfx_flush();
    vTaskDelay(pdMS_TO_TICKS(900));
    esp_restart();
}

/* ---------------- 卡片表 ---------------- */

const card_t g_cards[CARD_COUNT] = {
    { gallery_render, gallery_tick, gallery_click, NULL, NULL },
    { clock_render,  NULL,        NULL,         NULL, NULL },
    { weather_render, NULL,       NULL,         NULL, NULL },
    { woodfish_render, NULL,     woodfish_click, NULL, NULL },
    { lamp_render,  NULL,        lamp_click,   NULL, NULL },
    { timer_render, timer_tick,  timer_click,  timer_dbl, timer_long },
    { calendar_render, NULL,     NULL,         NULL, NULL },
    { clear_dev_render, NULL,    clear_dev_click, NULL, NULL },
};

/* ---------------- 菜单（覆盖层） ---------------- */
static int s_menu_open = 0;
static int s_menu_prev_sel = -1;      /* 上一次画的是哪一项 */
static int s_menu_anim_from = 0;      /* 滑动动画起始的那一项 */
static int s_menu_slide_from = 0;     /* 滑动起始时的横向偏移（px） */
static uint32_t s_menu_sel_at = 0;    /* 切换到当前项的时刻 */
#define MENU_SLIDE_MS 180
#define MENU_SLIDE_PX 62
#define MENU_ICON_Y  104               /* 三个图标共同的中心 y */
#define MENU_BADGE_R 31                /* 选中项的徽章圆半径 */
#define MENU_SIDE_R  29                /* 两侧项的细环半径 */
static const char *menu_labels[CARD_COUNT] = {
    /* 菜单名一律 2 个字：圆屏两侧的标签放不下 4 个字（会出圈） */
    "图库", "时钟", "天气", "木鱼",
    "氛围", "计时", "日历", "重置",
};

void menu_open(void) { s_menu_open = 1; s_menu_prev_sel = -1; s_menu_slide_from = 0; }
void menu_close(void) { s_menu_open = 0; }
int menu_is_open(void) { return s_menu_open; }

void menu_render(int sel, int count)
{
    if (!s_menu_open) return;
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    if (sel != s_menu_prev_sel) {
        int d = sel - s_menu_prev_sel;
        if (s_menu_prev_sel >= 0) {
            /* 环形选择：取最短方向（0 -> 7 要当成 -1，不是 +7） */
            if (d > count / 2) d -= count;
            if (d < -count / 2) d += count;
            s_menu_slide_from = -d * MENU_SLIDE_PX;
        } else {
            s_menu_slide_from = 0;
        }
        s_menu_anim_from = (s_menu_prev_sel >= 0) ? s_menu_prev_sel : sel;
        s_menu_prev_sel = sel;
        s_menu_sel_at = now;
    }
    int dt = (int)(now - s_menu_sel_at);
    int sliding = (dt < MENU_SLIDE_MS);

    /* 横向滑动：整排图标跟着走，到位后落定（缓出） */
    int slide = 0;
    if (sliding) {
        float t = (float)dt / MENU_SLIDE_MS;
        float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        slide = (int)(s_menu_slide_from * (1.0f - ease));
    }

    /* 按压反馈：选中项图标 scale 1 -> 1.25 -> 1，约 200ms */
    int bump = 0;
    if (dt < 200) {
        bump = (int)(25.0 * sin(3.14159265 * dt / 200.0));
    }

    /* 底板：卡片同款渐变，再压暗一档（菜单是覆盖层，要比卡片沉） */
    gfx_clear(COL_BG);
    gfx_fill_rect_blend(0, 0, GFX_W, GFX_H, gfx_color(0x00, 0x00, 0x00), 90);

    /* 光标三角（保留，尖朝下指着当前项） */
    gfx_draw_res("ui_cursor", 120 - 12, 42, 1);

    /* 滑动中画旧的那一组，动画结束后再换成新的一组 */
    int draw_sel = sliding ? s_menu_anim_from : sel;
    int idx[3] = { draw_sel - 1, draw_sel, draw_sel + 1 };
    int xs[3] = { 34, 96, 158 };
    const char *icons[CARD_COUNT] = {
        "card_gallery", "card_clock", "card_weather", "card_woodfish",
        "card_lamp", "card_timer", "card_calendar", "ui_check",
    };

    /* 先画徽章底衬（选中项 accent 描边 + 淡填充，两侧项极淡描边） */
    for (int k = 0; k < 3; k++) {
        int id = idx[k];
        if (id < 0) id += count;
        if (id >= count) id -= count;
        if (id < 0 || id >= CARD_COUNT) continue;
        int cx = xs[k] + 24 + slide;
        if (id == sel) {
            gfx_fill_circle_blend(cx, MENU_ICON_Y, MENU_BADGE_R, gfx_pal_accent(), 26);
            gfx_ring(cx, MENU_ICON_Y, MENU_BADGE_R, 1, gfx_pal_accent());
        } else {
            gfx_ring(cx, MENU_ICON_Y, MENU_SIDE_R, 1, gfx_pal_line());
        }
    }

    /* 再画图标与文字 */
    for (int k = 0; k < 3; k++) {
        int id = idx[k];
        if (id < 0) id += count;
        if (id >= count) id -= count;
        if (id < 0 || id >= CARD_COUNT) continue;
        int cx = xs[k] + 24 + slide;
        /* 图标 48x48 居中在 (xs+24, 98)；ui_check 是 24x24，用 200% 放到 48x48 */
        int base = (strcmp(icons[id], "ui_check") == 0) ? 200 : 100;
        if (id == sel && bump) base = base * (100 + bump) / 100;
        gfx_draw_res_scaled(icons[id], cx, MENU_ICON_Y, base);
        int w = gfx_text_cjk_width(menu_labels[id]);
        gfx_text_cjk(cx - w / 2, 150, menu_labels[id],
                     (id == sel) ? gfx_pal_fg() : gfx_pal_muted());
    }

    /* 左右提示箭头：落在屏幕的水平中线上（y=120），左右各贴边 */
    gfx_draw_res("ui_arrow_left", 2, 108, 1);
    gfx_draw_res("ui_arrow_right", GFX_W - 28, 108, 1);

    /* 底部进度点：当前项 accent 实心 */
    for (int i = 0; i < count; i++) {
        int cx = 120 + (i - (count - 1) / 2) * 14;
        if (i == sel) {
            gfx_fill_rect(cx - 2, 196, 5, 5, gfx_pal_accent());
        } else {
            gfx_fill_rect(cx - 1, 197, 3, 3, gfx_pal_line());
        }
    }
}


void cards_init(void)
{
    merit_load();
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
    s_gallery_failed = -1;
}

void cards_render(int card_id)
{
    if (card_id < 0 || card_id >= CARD_COUNT) return;
    if (card_id == 0 && s_gallery_drawn >= 0) {
        int n = photo_count();
        if (n > 0 && s_gallery_drawn == (s_photo_idx % n)) return;  /* 帧缓冲还是这张图，别重解 */
    }
    /* 这一张已经解码失败过：帧缓冲里显示的就是「图片无法显示」占位页，
     * 别再每帧重解（10fps 会刷屏、白烧 CPU）。等 cards_invalidate 或换张再试。 */
    if (card_id == 0 && s_gallery_failed >= 0) {
        int n = photo_count();
        if (n > 0 && s_gallery_failed == (s_photo_idx % n)) return;
    }
    s_gallery_drawn = -1;
    gfx_clear(COL_BG);
    g_cards[card_id].render();
}

/* ---------------- 未连接手机时的整屏页 ----------------
 * 不是卡片：没连上手机时整屏就这一页，按键全部屏蔽（见 main.c）。
 * 连上之后立刻切回卡片界面。 */
void cards_render_waiting(void)
{
    gfx_clear(COL_BG);
    /* 蓝牙图标 24x24 -> 放大 3 倍 = 72x72，居中偏上 */
    gfx_draw_res("ui_bluetooth", 120 - 36, 52, 3);
    gfx_text_cjk_center(150, "等待手机蓝牙连接", gfx_pal_fg());
    gfx_text_cjk_center(178, "打开 App 连接", gfx_pal_muted());
}
