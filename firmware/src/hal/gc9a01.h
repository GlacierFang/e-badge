/* GC9A01 圆屏驱动（ESP32-C3，4 线 SPI，SPI_MODE0）
 *
 * 约定：
 *   - RGB565，大端序发送（高字节先）
 *   - 必须开启反显 0x21（初始化序列里已含）
 *   - 方向寄存器 0x36 用 0x48（屏厂序列给定值）；若画面左右镜像改 0x08
 *   - 零偏移：col_offset = 0, row_offset = 0
 */
#ifndef GC9A01_H
#define GC9A01_H

#include <stdint.h>

/* 常用 RGB565 */
#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3))

void lcd_init(void);
void lcd_fill_rect(int x, int y, int w, int h, uint16_t color);
void lcd_blit_row(int x, int y, int w, const uint16_t *pixels);
/* 整屏刷新（一次 window，静态行缓冲） */
void lcd_blit_full(const uint16_t *pixels);
void lcd_fill_screen(uint16_t color);
void lcd_draw_pixel(int x, int y, uint16_t color);
void lcd_sleep(void);
void lcd_wake(void);

#endif /* GC9A01_H */
