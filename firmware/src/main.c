/* 电子吧唧 E-Badge —— M1 绘图栈自检
 *
 * 本阶段目标：
 *   1) 帧缓冲 + 绘图图元工作正常
 *   2) 颜色是否正色（反显 0x21 是否已开）
 *   3) 画面是否左右镜像（0x36 = 0x48 还是 0x08）
 *   4) 圆心与安全区是否与预期一致
 */
#include "gfx/gfx.h"
#include "hal/board.h"
#include "hal/gc9a01.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ebadge";

static void draw_test_pattern(void)
{
    /* 八色竖条：一眼看出颜色顺序与正反 */
    static const uint16_t colors[8] = {
        0xF800, 0xFFE0, 0x07E0, 0x07FF,
        0x001F, 0xF81F, 0xFFFF, 0x0000,
    };
    for (int i = 0; i < 8; i++) {
        gfx_fill_rect(i * (GFX_W / 8), 0, GFX_W / 8, GFX_H, colors[i]);
    }

    /* 安全区圆环（半径 105）—— 确认圆心与安全区 */
    gfx_draw_circle(GFX_W / 2, GFX_H / 2, SAFE_RADIUS, 0xFFFF);

    /* 二维码安全区：168x168（36~204） */
    gfx_draw_rect_outline(36, 36, 168, 168, 0xFFFF);

    /* 中轴滚动带 Y=90~150 */
    gfx_draw_line(0, SCROLL_BAND_TOP, GFX_W, SCROLL_BAND_TOP, 0x0000);
    gfx_draw_line(0, SCROLL_BAND_BOT, GFX_W, SCROLL_BAND_BOT, 0x0000);

    /* 中心标记 */
    gfx_fill_rect(GFX_W / 2 - 4, GFX_H / 2 - 4, 8, 8, 0xF81F);

    /* 字库自检：用 16x32 ASCII 写一行 */
    gfx_draw_text_center(100, "E-Badge", &font_16x32, 0xFFFF);
    gfx_draw_text_center(140, "16:20", &font_12x24, 0xFFFF);
}

void app_main(void)
{
    ESP_LOGI(TAG, "电子吧唧 E-Badge 固件启动");
    gfx_init();
    lcd_init();
    draw_test_pattern();
    gfx_flush();
    ESP_LOGI(TAG, "测试图案已显示");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
