/* GC9A01 驱动实现 */
#include "gc9a01.h"
#include "gc9a01_init.h"
#include "board.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "gc9a01";

#define LCD_SPI_HZ (20 * 1000 * 1000)
#define LCD_CMD_DELAY_MS 120

static spi_device_handle_t s_spi;

static void lcd_write_raw(const uint8_t *data, size_t len, bool is_cmd)
{
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = data,
    };
    gpio_set_level(PIN_LCD_DC, is_cmd ? 0 : 1);
    gpio_set_level(PIN_LCD_CS, 0);
    spi_device_polling_transmit(s_spi, &t);
    gpio_set_level(PIN_LCD_CS, 1);
}

static void lcd_cmd(uint8_t c)
{
    lcd_write_raw(&c, 1, true);
}

static void lcd_data(const uint8_t *d, size_t n)
{
    lcd_write_raw(d, n, false);
}

/* 跑一遍初始化序列：格式为 cmd, len, data... */
static void lcd_run_init_seq(void)
{
    const uint8_t *p = gc9a01_init_seq;
    int end = GC9A01_INIT_SEQ_LEN;
    for (int i = 0; i < end;) {
        uint8_t cmd = p[i++];
        uint8_t len = p[i++];
        if (len == 0) {
            lcd_cmd(cmd);
            /* 反显与休眠唤醒后需要稳定时间 */
            if (cmd == 0x21 || cmd == 0x11) {
                vTaskDelay(pdMS_TO_TICKS(LCD_CMD_DELAY_MS));
            }
        } else {
            /* DMA 的 tx_buffer 需要在内部 RAM：把 flash 里的序列拷到栈上再发 */
            uint8_t tmp[64];
            if (len > sizeof(tmp)) { i += len; continue; }
            memcpy(tmp, &p[i], len);
            lcd_cmd(cmd);
            lcd_data(tmp, len);
            i += len;
        }
    }
}

void lcd_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_LCD_DC) | (1ULL << PIN_LCD_CS) | (1ULL << PIN_LCD_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
    gpio_set_level(PIN_LCD_CS, 1);
    gpio_set_level(PIN_LCD_DC, 0);

    /* 硬复位 */
    gpio_set_level(PIN_LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    /* 只用 MOSI（屏幕不回读），把 MISO 让出来给按键 */
    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_LCD_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = LCD_SPI_HZ,
        .mode = 0,                 /* SPI_MODE0：SCL 空闲低，首沿采样 */
        .spics_io_num = -1,        /* CS 由我们自己拉（引脚固定 GPIO10） */
        .queue_size = 1,
        .flags = SPI_DEVICE_HALFDUPLEX,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &s_spi));

    lcd_run_init_seq();
    ESP_LOGI(TAG, "GC9A01 初始化完成");
}

static void lcd_set_window(int x, int y, int w, int h)
{
    uint8_t buf[4];
    lcd_cmd(0x2A);               /* 列地址 */
    buf[0] = (uint8_t)(x >> 8);  buf[1] = (uint8_t)(x & 0xFF);
    buf[2] = (uint8_t)((x + w - 1) >> 8); buf[3] = (uint8_t)((x + w - 1) & 0xFF);
    lcd_data(buf, 4);

    lcd_cmd(0x2B);               /* 行地址 */
    buf[0] = (uint8_t)(y >> 8);  buf[1] = (uint8_t)(y & 0xFF);
    buf[2] = (uint8_t)((y + h - 1) >> 8); buf[3] = (uint8_t)((y + h - 1) & 0xFF);
    lcd_data(buf, 4);

    lcd_cmd(0x2C);               /* 写内存 */
}

void lcd_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_WIDTH)  w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
    if (w <= 0 || h <= 0) return;

    uint8_t px[2] = { (uint8_t)(color >> 8), (uint8_t)(color & 0xFF) };
    size_t row_bytes = (size_t)w * 2;
    uint8_t *row = malloc(row_bytes);
    if (!row) return;
    for (int i = 0; i < w; i++) { row[i * 2] = px[0]; row[i * 2 + 1] = px[1]; }

    lcd_set_window(x, y, w, h);
    for (int j = 0; j < h; j++) {
        lcd_data(row, row_bytes);
    }
    free(row);
}

/* 把一行 RGB565 像素刷到屏上（大端序） */
void lcd_blit_row(int x, int y, int w, const uint16_t *pixels)
{
    if (w <= 0) return;
    uint8_t *buf = malloc((size_t)w * 2);
    if (!buf) return;
    for (int i = 0; i < w; i++) {
        buf[i * 2] = (uint8_t)(pixels[i] >> 8);
        buf[i * 2 + 1] = (uint8_t)(pixels[i] & 0xFF);
    }
    lcd_set_window(x, y, w, 1);
    lcd_data(buf, (size_t)w * 2);
    free(buf);
}

void lcd_fill_screen(uint16_t color)
{
    lcd_fill_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, color);
}

void lcd_draw_pixel(int x, int y, uint16_t color)
{
    if (x < 0 || y < 0 || x >= LCD_WIDTH || y >= LCD_HEIGHT) return;
    uint8_t px[2] = { (uint8_t)(color >> 8), (uint8_t)(color & 0xFF) };
    lcd_set_window(x, y, 1, 1);
    lcd_data(px, 2);
}

void lcd_sleep(void)
{
    lcd_cmd(0x10);               /* 休眠 */
    vTaskDelay(pdMS_TO_TICKS(120));
}

void lcd_wake(void)
{
    lcd_cmd(0x11);               /* 唤醒 */
    vTaskDelay(pdMS_TO_TICKS(LCD_CMD_DELAY_MS));
}

/* 整屏刷新：一次设好窗口，逐行把 RGB565 大端序刷进去（静态行缓冲，无 malloc） */
void lcd_blit_full(const uint16_t *pixels)
{
    static uint8_t line[LCD_WIDTH * 2];
    lcd_set_window(0, 0, LCD_WIDTH, LCD_HEIGHT);
    for (int y = 0; y < LCD_HEIGHT; y++) {
        const uint16_t *src = &pixels[y * LCD_WIDTH];
        for (int i = 0; i < LCD_WIDTH; i++) {
            /* 实测这块屏 0x21 反显没生效（显示成负片）—— 刷出时统一取反一次：
             * 帧缓冲里存的是“已补偿”的 0xFFFF-D，这里再取反回 D，面板直接出正色。 */
            uint16_t v = (uint16_t)(0xFFFF - src[i]);
            line[i * 2] = (uint8_t)(v >> 8);
            line[i * 2 + 1] = (uint8_t)(v & 0xFF);
        }
        lcd_data(line, sizeof(line));
    }
}
