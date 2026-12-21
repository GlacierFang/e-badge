#include "gfx.h"
#include "fonts.h"
#include "hal/gc9a01.h"
#include "res/res_images.h"
#include "res/font_cjk16.h"

#include <math.h>
#include <string.h>

/* 帧缓冲：240*240*2 = 115200 字节，常驻 .bss（C3 无 PSRAM，这块是 SRAM 大头） */
static uint16_t s_fb[GFX_W * GFX_H];
static int s_dim = 0;

/* 背景纵深：纯色 -> 中心亮度 +6% 的径向渐变。
 * 按「到中心的距离平方」查表（表长 1900，索引 = d2>>4），省掉逐像素 sqrt。 */
#define GRAD_STEP 16
#define GRAD_MAX  1900
static uint16_t s_grad[2][GRAD_MAX];   /* [0]=正常 [1]=待机暗色 */

const font_t font_6x12  = { font_ascii_1206, 6,  12, 12 };
const font_t font_8x16  = { font_ascii_1608, 8,  16, 16 };
const font_t font_12x24 = { font_ascii_2412, 12, 24, 48 };
const font_t font_16x32 = { font_ascii_3216, 16, 32, 64 };

uint16_t gfx_color(uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t v = (uint16_t)((((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)));
    return (uint16_t)(0xFFFF - v);   /* 反显补偿 */
}

/* 生成背景渐变表：中心比边缘亮 6%（待机版再整体 x0.45） */
static void grad_build(int dim, uint16_t *out)
{
    for (int i = 0; i < GRAD_MAX; i++) {
        double d2 = (double)i * GRAD_STEP;
        double dist = sqrt(d2);
        double t = dist / 118.0;
        if (t > 1.0) t = 1.0;
        double k = 1.06 - 0.06 * t * t;      /* 中心 1.06 -> 边缘 1.00 */
        int r = (int)(0x0E * k + 0.5);
        int g = (int)(0x11 * k + 0.5);
        int b = (int)(0x16 * k + 0.5);
        if (dim) {
            r = r * GFX_DIM_K / 100;
            g = g * GFX_DIM_K / 100;
            b = b * GFX_DIM_K / 100;
        }
        out[i] = gfx_color((uint8_t)r, (uint8_t)g, (uint8_t)b);
    }
}

void gfx_init(void)
{
    memset(s_fb, 0, sizeof(s_fb));
    s_dim = 0;
    grad_build(0, s_grad[0]);
    grad_build(1, s_grad[1]);
}

void gfx_set_dim(int dim)
{
    s_dim = dim ? 1 : 0;
}

int gfx_dim(void)
{
    return s_dim;
}


/* 暗色板 = 正常色 x 0.45（自动派生，改色板时不用再手工维护一套暗色） */
uint16_t gfx_dim_color(uint8_t r, uint8_t g, uint8_t b)
{
    return gfx_color((uint8_t)(r * GFX_DIM_K / 100),
                     (uint8_t)(g * GFX_DIM_K / 100),
                     (uint8_t)(b * GFX_DIM_K / 100));
}

uint16_t gfx_pal_bg(void)    { return s_dim ? gfx_dim_color(0x0E, 0x11, 0x16) : COL_BG; }
uint16_t gfx_pal_fg(void)    { return s_dim ? gfx_dim_color(0xE8, 0xEC, 0xF2) : COL_FG; }
uint16_t gfx_pal_muted(void) { return s_dim ? gfx_dim_color(0x8A, 0x94, 0xA6) : COL_MUTED; }
uint16_t gfx_pal_accent(void){ return s_dim ? gfx_dim_color(0xFF, 0xC2, 0x4B) : COL_ACCENT; }
uint16_t gfx_pal_line(void)  { return s_dim ? gfx_dim_color(0x3A, 0x42, 0x52) : COL_LINE; }
uint16_t gfx_pal_shadow(void){ return s_dim ? gfx_dim_color(0x06, 0x07, 0x0A) : gfx_color(0x06, 0x07, 0x0A); }

void gfx_clear(uint16_t color)
{
    (void)color;
    const uint16_t *g = s_grad[s_dim ? 1 : 0];
    for (int y = 0; y < GFX_H; y++) {
        int dy = y - 120;
        uint16_t *row = &s_fb[y * GFX_W];
        for (int x = 0; x < GFX_W; x++) {
            int dx = x - 120;
            int idx = (dx * dx + dy * dy) >> 4;
            if (idx >= GRAD_MAX) idx = GRAD_MAX - 1;
            row[x] = g[idx];
        }
    }
}

void gfx_pixel(int x, int y, uint16_t color)
{
    if (x < 0 || y < 0 || x >= GFX_W || y >= GFX_H) return;
    s_fb[y * GFX_W + x] = color;
}

void gfx_blend(int x, int y, uint16_t color, uint8_t alpha)
{
    if (x < 0 || y < 0 || x >= GFX_W || y >= GFX_H) return;
    if (alpha == 0) return;
    if (alpha >= 255) {
        s_fb[y * GFX_W + x] = color;
        return;
    }
    uint16_t dst = s_fb[y * GFX_W + x];
    uint16_t r = (uint16_t)(((color >> 11) & 0x1F) * 255 / 31);
    uint16_t g = (uint16_t)(((color >> 5) & 0x3F) * 255 / 63);
    uint16_t b = (uint16_t)((color & 0x1F) * 255 / 31);
    uint16_t dr = (uint16_t)(((dst >> 11) & 0x1F) * 255 / 31);
    uint16_t dg = (uint16_t)(((dst >> 5) & 0x3F) * 255 / 63);
    uint16_t db = (uint16_t)((dst & 0x1F) * 255 / 31);
    uint16_t nr = (uint16_t)((r * alpha + dr * (255 - alpha)) / 255);
    uint16_t ng = (uint16_t)((g * alpha + dg * (255 - alpha)) / 255);
    uint16_t nb = (uint16_t)((b * alpha + db * (255 - alpha)) / 255);
    s_fb[y * GFX_W + x] = (uint16_t)((nr >> 3) << 11 | (ng >> 2) << 5 | (nb >> 3));
}

void gfx_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > GFX_W)  w = GFX_W - x;
    if (y + h > GFX_H) h = GFX_H - y;
    for (int j = y; j < y + h; j++) {
        uint16_t *row = &s_fb[j * GFX_W + x];
        for (int i = 0; i < w; i++) row[i] = color;
    }
}

void gfx_fill_circle(int cx, int cy, int r, uint16_t color)
{
    if (r <= 0) return;
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            if (x * x + y * y <= r * r) gfx_pixel(cx + x, cy + y, color);
        }
    }
}

void gfx_fill_rect_blend(int x, int y, int w, int h, uint16_t color, uint8_t alpha)
{
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) {
            gfx_blend(i, j, color, alpha);
        }
    }
}

void gfx_fill_circle_blend(int cx, int cy, int r, uint16_t color, uint8_t alpha)
{
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            if (x * x + y * y <= r * r) gfx_blend(cx + x, cy + y, color, alpha);
        }
    }
}

void gfx_ring(int cx, int cy, int r, int thick, uint16_t color)
{
    if (r <= 0) return;
    int outer = r * r;
    int inner = (r - thick) * (r - thick);
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            int d = x * x + y * y;
            if (d <= outer && d >= inner) gfx_pixel(cx + x, cy + y, color);
        }
    }
}

void gfx_arc(int cx, int cy, int r, int deg0, int deg1, int thick, uint16_t color)
{
    float step = 0.6f;
    for (float deg = (float)deg0; deg <= (float)deg1; deg += step) {
        float rad = deg * 0.0174532925f;
        int x = cx + (int)(r * cosf(rad));
        int y = cy + (int)(r * sinf(rad));
        for (int t = 0; t < thick; t++) {
            gfx_pixel(x, y - t + thick / 2, color);
            gfx_pixel(x, y, color);
        }
    }
}

void gfx_line(int x0, int y0, int x1, int y1, uint16_t color, int w)
{
    int n = (int)(fabsf((float)(x1 - x0)) > fabsf((float)(y1 - y0))
                    ? fabsf((float)(x1 - x0)) : fabsf((float)(y1 - y0))) + 1;
    for (int k = 0; k <= n; k++) {
        float x = x0 + (float)(x1 - x0) * k / n;
        float y = y0 + (float)(y1 - y0) * k / n;
        for (int ox = 0; ox < w; ox++) {
            for (int oy = 0; oy < w; oy++) {
                gfx_pixel((int)x + ox, (int)y + oy, color);
            }
        }
    }
}

void gfx_draw_rect_outline(int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0) return;
    gfx_line(x, y, x + w - 1, y, color, 1);
    gfx_line(x, y + h - 1, x + w - 1, y + h - 1, color, 1);
    gfx_line(x, y, x, y + h - 1, color, 1);
    gfx_line(x + w - 1, y, x + w - 1, y + h - 1, color, 1);
}
void gfx_text_ascii(int x, int y, const char *s, const font_t *font, uint16_t color)
{
    const uint8_t *data = font->data;
    int stride = (font->w + 7) / 8;
    int bpc = stride * font->h;
    int cx = x;
    for (const char *p = s; *p; p++) {
        int idx = (unsigned char)*p - 32;
        if (idx >= 0) {
            for (int row = 0; row < font->h; row++) {
                for (int col = 0; col < font->w; col++) {
                    uint8_t byte = data[idx * bpc + row * stride + (col >> 3)];
                    /* 这套点阵 **bit0 在左**（屏厂字库惯例） */
                    if ((byte >> (col & 7)) & 1) gfx_pixel(cx + col, y + row, color);
                }
            }
        }
        cx += font->w + 1;
    }
}

void gfx_text_ascii_center(int y, const char *s, const font_t *font, uint16_t color)
{
    int len = 0;
    for (const char *p = s; *p; p++) len++;
    int w = len * (font->w + 1) - 1;
    int x = (GFX_W - w) / 2;
    if (x < 0) x = 0;
    gfx_text_ascii(x, y, s, font, color);
}

/* 大字浮雕：暗色在 (+1,+1) 画一遍，正色再画一遍 —— 看起来有厚度，
 * 成本就是多画一次字（无额外资源）。 */
void gfx_text_ascii_emboss(int x, int y, const char *s, const font_t *font,
                            uint16_t fg, uint16_t shadow)
{
    gfx_text_ascii(x + 1, y + 1, s, font, shadow);
    gfx_text_ascii(x, y, s, font, fg);
}

void gfx_text_ascii_center_emboss(int y, const char *s, const font_t *font,
                                  uint16_t fg, uint16_t shadow)
{
    int len = 0;
    for (const char *p = s; *p; p++) len++;
    int w = len * (font->w + 1) - 1;
    int x = (GFX_W - w) / 2;
    if (x < 0) x = 0;
    gfx_text_ascii(x + 1, y + 1, s, font, shadow);
    gfx_text_ascii(x, y, s, font, fg);
}

/** UTF-8 解码一个码位；非法字节当 '?' 处理。返回后继指针。 */
static const char *utf8_next(const char *p, uint32_t *cp)
{
    unsigned char c = (unsigned char)p[0];
    if (c < 0x80) { *cp = c; return p + 1; }
    if ((c & 0xE0) == 0xC0 && p[1]) {
        *cp = (uint32_t)(((c & 0x1F) << 6) | ((unsigned char)p[1] & 0x3F));
        return p + 2;
    }
    if ((c & 0xF0) == 0xE0 && p[1] && p[2]) {
        *cp = (uint32_t)(((c & 0x0F) << 12) | (((unsigned char)p[1] & 0x3F) << 6) |
                        ((unsigned char)p[2] & 0x3F));
        return p + 3;
    }
    if ((c & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
        *cp = (uint32_t)(((c & 0x07) << 18) | (((unsigned char)p[1] & 0x3F) << 12) |
                        (((unsigned char)p[2] & 0x3F) << 6) | ((unsigned char)p[3] & 0x3F));
        return p + 4;
    }
    *cp = '?';
    return p + 1;
}

/* 混合文本（中文 + ASCII）的像素宽度：ASCII 9px，其它（16x16 字库）17px */
int gfx_text_cjk_width(const char *s)
{
    int w = 0;
    for (const char *p = s; *p;) {
        uint32_t cp;
        p = utf8_next(p, &cp);
        w += (cp < 0x80) ? 9 : 17;
    }
    return w > 0 ? w - 1 : 0;
}

void gfx_text_cjk(int x, int y, const char *s, uint16_t color)
{
    int cx = x;
    for (const char *p = s; *p;) {
        uint32_t cp;
        p = utf8_next(p, &cp);
        if (cp < 0x80) {
            /* ASCII 走 8x16 */
            const uint8_t *data = font_8x16.data;
            int idx = (int)cp - 32;
            if (idx >= 0) {
                for (int row = 0; row < 16; row++) {
                    for (int col = 0; col < 8; col++) {
                        uint8_t byte = data[idx * 16 + row + (col >> 3)];
                        if ((byte >> (col & 7)) & 1) gfx_pixel(cx + col, y + row, color);
                    }
                }
            }
            cx += 9;
            continue;
        }
        /* 字库按 codepoint 升序 -> 二分查找 */
        const cjk_glyph_t *g = NULL;
        int lo = 0, hi = FONT_CJK16_COUNT - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (font_cjk16[mid].cp == cp) { g = &font_cjk16[mid]; break; }
            if (font_cjk16[mid].cp < cp) lo = mid + 1;
            else hi = mid - 1;
        }
        if (g) {
            for (int row = 0; row < 16; row++) {
                for (int col = 0; col < 16; col++) {
                    uint8_t byte = g->bits[row * 2 + (col >> 3)];
                    /* Unifont 子集是 bit7 在左 */
                    if ((byte >> (7 - (col & 7))) & 1) gfx_pixel(cx + col, y + row, color);
                }
            }
        }
        cx += 17;
    }
}

void gfx_text_cjk_center(int y, const char *s, uint16_t color)
{
    int w = gfx_text_cjk_width(s);
    int x = (GFX_W - w) / 2;
    if (x < 0) x = 0;
    gfx_text_cjk(x, y, s, color);
}

const void *gfx_res(const char *name, int *w, int *h)
{
    const res_img_t *r = res_image(name);
    if (!r) return NULL;
    if (w) *w = r->w;
    if (h) *h = r->h;
    return r->px;
}

int gfx_draw_res(const char *name, int x, int y, int scale)
{
    int w = 0, h = 0;
    const uint8_t *px = (const uint8_t *)gfx_res(name, &w, &h);
    if (!px) return -1;
    if (scale < 1) scale = 1;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            const uint8_t *p = px + (j * w + i) * 3;
            uint16_t v = (uint16_t)((p[0] << 8) | p[1]);   /* 存的是取反后的值 */
            uint8_t a = p[2];
            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    gfx_blend(x + i * scale + sx, y + j * scale + sy, v, a);
                }
            }
        }
    }
    return 0;
}


int gfx_draw_res_scaled(const char *name, int cx, int cy, int pct)
{
    int w = 0, h = 0;
    const uint8_t *px = (const uint8_t *)gfx_res(name, &w, &h);
    if (!px || pct <= 0) return -1;
    int dw = w * pct / 100;
    int dh = h * pct / 100;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int ox = cx - dw / 2;
    int oy = cy - dh / 2;
    for (int j = 0; j < dh; j++) {
        int sy = j * h / dh;
        for (int i = 0; i < dw; i++) {
            int sx = i * w / dw;
            const uint8_t *p = px + (sy * w + sx) * 3;
            uint16_t v = (uint16_t)((p[0] << 8) | p[1]);
            uint8_t a = p[2];
            gfx_blend(ox + i, oy + j, v, a);
        }
    }
    return 0;
}

void gfx_flush(void)
{
    lcd_blit_full(s_fb);
}
