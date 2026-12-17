#include "gfx.h"
#include "fonts.h"
#include "hal/gc9a01.h"

#include <string.h>
#include <math.h>

/* 帧缓冲：240*240*2 = 115200 字节，常驻 .bss */
static uint16_t s_fb[GFX_W * GFX_H];

const font_t font_6x12  = { font_ascii_1206, 6,  12, 12 };
const font_t font_8x16  = { font_ascii_1608, 8,  16, 16 };
const font_t font_12x24 = { font_ascii_2412, 12, 24, 48 };
const font_t font_16x32 = { font_ascii_3216, 16, 32, 64 };

uint16_t gfx_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

void gfx_init(void)
{
    memset(s_fb, 0, sizeof(s_fb));
}

void gfx_clear(uint16_t color)
{
    for (int i = 0; i < GFX_W * GFX_H; i++) {
        s_fb[i] = color;
    }
}

void gfx_pixel(int x, int y, uint16_t color)
{
    if (x < 0 || y < 0 || x >= GFX_W || y >= GFX_H) return;
    s_fb[y * GFX_W + x] = color;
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

void gfx_draw_rect_outline(int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0) return;
    gfx_draw_line(x, y, x + w - 1, y, color);
    gfx_draw_line(x, y + h - 1, x + w - 1, y + h - 1, color);
    gfx_draw_line(x, y, x, y + h - 1, color);
    gfx_draw_line(x + w - 1, y, x + w - 1, y + h - 1, color);
}

void gfx_fill_circle(int cx, int cy, int r, uint16_t color)
{
    if (r <= 0) return;
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            if (x * x + y * y <= r * r) {
                gfx_pixel(cx + x, cy + y, color);
            }
        }
    }
}

void gfx_draw_circle(int cx, int cy, int r, uint16_t color)
{
    if (r <= 0) return;
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        gfx_pixel(cx + x, cy + y, color);
        gfx_pixel(cx + y, cy + x, color);
        gfx_pixel(cx - y, cy + x, color);
        gfx_pixel(cx - x, cy + y, color);
        gfx_pixel(cx - x, cy - y, color);
        gfx_pixel(cx - y, cy - x, color);
        gfx_pixel(cx + y, cy - x, color);
        gfx_pixel(cx + x, cy - y, color);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

/* 角度制：0 度在正右方，顺时针为正（屏幕 y 向下，sin 直接当 y 偏移） */
void gfx_draw_arc(int cx, int cy, int r, int deg_start, int deg_end, uint16_t color)
{
    int steps = deg_end - deg_start;
    if (steps < 0) steps = -steps;
    if (steps == 0) return;
    int step = r > 60 ? 1 : (r > 30 ? 2 : 3);
    for (int i = 0; i <= steps; i += step) {
        float a = (float)(deg_start + (deg_end - deg_start) * i / steps) * 0.0174532925f;
        int px = cx + (int)(r * cosf(a));
        int py = cy + (int)(r * sinf(a));
        gfx_pixel(px, py, color);
    }
}

void gfx_draw_line(int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx > 0 ? 1 : -1, sy = dy > 0 ? 1 : -1;
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    int err = dx - dy;
    while (true) {
        gfx_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

void gfx_blit_bitmap(int x, int y, int w, int h, const uint16_t *bmp)
{
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            gfx_pixel(x + i, y + j, bmp[j * w + i]);
        }
    }
}

/* 最近邻缩放（木鱼回弹用） */
void gfx_blit_scaled(int x, int y, int w, int h, const uint16_t *bmp, int scale_pct)
{
    if (scale_pct <= 0) return;
    int dw = w * scale_pct / 100;
    int dh = h * scale_pct / 100;
    int ox = x + (w - dw) / 2;
    int oy = y + (h - dh) / 2;
    for (int j = 0; j < dh; j++) {
        int sy = j * h / dh;
        for (int i = 0; i < dw; i++) {
            int sx = i * w / dw;
            gfx_pixel(ox + i, oy + j, bmp[sy * w + sx]);
        }
    }
}

void gfx_draw_char(int x, int y, char ch, const font_t *font, uint16_t fg)
{
    if (ch < 32 || ch > 126) ch = '?';
    int idx = ch - 32;
    int row_bytes = (font->w + 7) / 8;
    for (int row = 0; row < font->h; row++) {
        for (int col = 0; col < font->w; col++) {
            int byte = font->data[idx * font->bytes_per_char + row * row_bytes + (col >> 3)];
            int bit = (byte >> (7 - (col & 7))) & 1;
            if (bit) gfx_pixel(x + col, y + row, fg);
        }
    }
}

void gfx_draw_text(int x, int y, const char *text, const font_t *font, uint16_t fg)
{
    int cx = x;
    for (const char *p = text; *p; p++) {
        gfx_draw_char(cx, y, *p, font, fg);
        cx += font->w + 1;
    }
}

void gfx_draw_text_center(int y, const char *text, const font_t *font, uint16_t fg)
{
    int len = 0;
    for (const char *p = text; *p; p++) len++;
    int w = len * (font->w + 1) - 1;
    int x = (GFX_W - w) / 2;
    if (x < 0) x = 0;
    gfx_draw_text(x, y, text, font, fg);
}

int gfx_in_safe_area(int x, int y)
{
    int dx = x - GFX_W / 2, dy = y - GFX_H / 2;
    return (dx * dx + dy * dy) <= (SAFE_RADIUS * SAFE_RADIUS);
}

void gfx_flush(void)
{
    /* 逐行刷：GC9A01 连续写内存时每行开头重设窗口更稳 */
    for (int y = 0; y < GFX_H; y++) {
        lcd_blit_row(0, y, GFX_W, &s_fb[y * GFX_W]);
    }
}
