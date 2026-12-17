/* 电子吧唧 —— 板级引脚定义
 *
 * 硬件：ESP32-C3 SuperMini（4MB Flash，无 PSRAM）
 *      GMT128-02 圆屏（GC9A01，240x240，4 线 SPI，背光常亮无 BLK 脚）
 *      单微动按键（脚不分正负）
 *
 * 接线（规格书 §1）：
 *   SCL -> GPIO4   SDA -> GPIO6   DC -> GPIO7   CS -> GPIO10   RST -> GPIO3
 *   按键 -> GPIO5（内部上拉，低电平触发）
 */
#ifndef BOARD_H
#define BOARD_H

#define PIN_LCD_SCLK 4
#define PIN_LCD_MOSI 6
#define PIN_LCD_DC   7
#define PIN_LCD_CS   10
#define PIN_LCD_RST  3
#define PIN_BUTTON   5

#define LCD_WIDTH  240
#define LCD_HEIGHT 240

/* 圆屏安全区（规格书 §3）
 *   核心安全区：半径 <= 105px
 *   二维码安全区：内接正方形 168x168（坐标 36~204）
 *   滚动带：Y = 90~150
 */
#define SAFE_RADIUS      105
#define QR_SAFE_X        36
#define QR_SAFE_Y        36
#define QR_SAFE_SIZE     168
#define SCROLL_BAND_TOP  90
#define SCROLL_BAND_BOT  150

#endif /* BOARD_H */
