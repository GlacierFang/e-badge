/* 轻量绘图栈（无 LVGL）
 *
 * 一块 240x240 RGB565 帧缓冲常驻 DRAM（约 115KB），所有图元先画进帧缓冲，
 * 再整屏刷到 GC9A01。圆屏安全区规矩见 board.h：
 *   关键元素半径 <= 105px；二维码 36~204；长文本只在 Y=90~150。
 */
#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include "hal/board.h"

#define GFX_W LCD_WIDTH
#define GFX_H LCD_HEIGHT

typedef struct {
    const uint8_t *data;
    uint8_t w;
    uint8_t h;
    uint8_t bytes_per_char;
} font_t;

/* 四档 ASCII 字库（自动生成于 gfx/fonts.h） */
extern const font_t font_6x12;
extern const font_t font_8x16;
extern const font_t font_12x24;
extern const font_t font_16x32;

uint16_t gfx_rgb565(uint8_t r, uint8_t g, uint8_t b);

void gfx_init(void);
void gfx_clear(uint16_t color);
void gfx_pixel(int x, int y, uint16_t color);
void gfx_fill_rect(int x, int y, int w, int h, uint16_t color);
void gfx_fill_circle(int cx, int cy, int r, uint16_t color);
void gfx_draw_rect_outline(int x, int y, int w, int h, uint16_t color);
void gfx_draw_circle(int cx, int cy, int r, uint16_t color);
void gfx_draw_arc(int cx, int cy, int r, int deg_start, int deg_end, uint16_t color);
void gfx_draw_line(int x0, int y0, int x1, int y1, uint16_t color);
void gfx_blit_bitmap(int x, int y, int w, int h, const uint16_t *bmp);
void gfx_blit_scaled(int x, int y, int w, int h, const uint16_t *bmp, int scale_pct);
void gfx_draw_char(int x, int y, char ch, const font_t *font, uint16_t fg);
void gfx_draw_text(int x, int y, const char *text, const font_t *font, uint16_t fg);
void gfx_draw_text_center(int y, const char *text, const font_t *font, uint16_t fg);

/* 安全区检查：关键元素是否落在半径 <= SAFE_RADIUS 内 */
int gfx_in_safe_area(int x, int y);

/* 整屏刷到屏 */
void gfx_flush(void);

#endif /* GFX_H */
