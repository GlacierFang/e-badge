/* 轻量绘图栈（不用 LVGL）
 *
 * 一块 240x240 RGB565 帧缓冲常驻 DRAM（约 115KB），所有图元先画进帧缓冲，
 * 再整屏刷到 GC9A01。
 *
 * 圆屏安全区（board.h）：关键元素半径 <= 105px；二维码落在 36..204；
 * 长文本只在 Y=90..150。
 *
 * 颜色约定：屏厂初始化序列要求开反显 0x21 —— RGB565 屏上等于**像素取反**。
 * 所以对外的颜色一律走 gfx_color()（内部取反），素材数组也已存成取反后的值，
 * 两边一致，看到的就是设计原色。
 */
#ifndef EBADGE_GFX_H
#define EBADGE_GFX_H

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

/* 四档 ASCII 点阵（自动生成于 gfx/fonts.h）—— **bit0 在左** */
extern const font_t font_6x12;
extern const font_t font_8x16;
extern const font_t font_12x24;
extern const font_t font_16x32;

/* 色板（内部已取反补偿，直接用即可） */
#define COL_BG      gfx_color(0x0E, 0x11, 0x16)
#define COL_FG      gfx_color(0xE8, 0xEC, 0xF2)
#define COL_MUTED   gfx_color(0x8A, 0x94, 0xA6)
#define COL_ACCENT  gfx_color(0xFF, 0xC2, 0x4B)
#define COL_LINE    gfx_color(0x3A, 0x42, 0x52)

uint16_t gfx_color(uint8_t r, uint8_t g, uint8_t b);
/* 待机暗色板**自动派生**：正常色 x 0.45（不再手写死一套 COL_DIM_*） */
#define GFX_DIM_K 45
uint16_t gfx_dim_color(uint8_t r, uint8_t g, uint8_t b);
/* 调色板助手：降亮待机时自动换成暗色板 */
uint16_t gfx_pal_bg(void);
uint16_t gfx_pal_fg(void);
uint16_t gfx_pal_muted(void);
uint16_t gfx_pal_accent(void);
uint16_t gfx_pal_line(void);
/* 大字浮雕的暗部（比背景更暗） */
uint16_t gfx_pal_shadow(void);

void gfx_init(void);
void gfx_clear(uint16_t color);
void gfx_set_dim(int dim);
int  gfx_dim(void);

void gfx_pixel(int x, int y, uint16_t color);
void gfx_blend(int x, int y, uint16_t color, uint8_t alpha);
void gfx_fill_rect(int x, int y, int w, int h, uint16_t color);
void gfx_fill_circle(int cx, int cy, int r, uint16_t color);
/* 带混色的版本（菜单压暗、徽章底衬要用） */
void gfx_fill_rect_blend(int x, int y, int w, int h, uint16_t color, uint8_t alpha);
void gfx_fill_circle_blend(int cx, int cy, int r, uint16_t color, uint8_t alpha);
void gfx_ring(int cx, int cy, int r, int thick, uint16_t color);
void gfx_arc(int cx, int cy, int r, int deg0, int deg1, int thick, uint16_t color);
void gfx_line(int x0, int y0, int x1, int y1, uint16_t color, int w);
void gfx_draw_rect_outline(int x, int y, int w, int h, uint16_t color);

void gfx_text_ascii(int x, int y, const char *s, const font_t *font, uint16_t color);
void gfx_text_ascii_center(int y, const char *s, const font_t *font, uint16_t color);
/* 大字浮雕：先在 (+1,+1) 画一遍暗色，再画正色 —— 零额外 flash 成本 */
void gfx_text_ascii_emboss(int x, int y, const char *s, const font_t *font,
                            uint16_t fg, uint16_t shadow);
void gfx_text_ascii_center_emboss(int y, const char *s, const font_t *font,
                                  uint16_t fg, uint16_t shadow);
void gfx_text_cjk(int x, int y, const char *s, uint16_t color);
void gfx_text_cjk_center(int y, const char *s, uint16_t color);
/* 混合文本像素宽度（UTF-8 解码后按字形算） */
int  gfx_text_cjk_width(const char *s);

/* 素材（自动生成于 res/res_*.h，名字如 weather_clear / card_clock） */
int gfx_draw_res(const char *name, int x, int y, int scale);
int gfx_draw_res_scaled(const char *name, int cx, int cy, int pct);
const void *gfx_res(const char *name, int *w, int *h);

void gfx_flush(void);

#endif /* EBADGE_GFX_H */
