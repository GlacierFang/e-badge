/* 电子吧唧 E-Badge —— M0 点亮屏
 *
 * 本阶段目标：把屏点亮并验证
 *   1) 颜色是否正色（反显 0x21 是否已开）
 *   2) 画面是否左右镜像（0x36 = 0x48 还是 0x08）
 *   3) 圆屏安全区是否与预期一致
 */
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
        RGB565(255, 0, 0), RGB565(255, 255, 0), RGB565(0, 255, 0), RGB565(0, 255, 255),
        RGB565(0, 0, 255), RGB565(255, 0, 255), RGB565(255, 255, 255), RGB565(0, 0, 0),
    };
    for (int i = 0; i < 8; i++) {
        lcd_fill_rect(i * (LCD_WIDTH / 8), 0, LCD_WIDTH / 8, LCD_HEIGHT, colors[i]);
    }

    /* 中心标记（像素级定位参考）：正中心 8x8 品红 + 左上角 4x4 绿 */
    lcd_fill_rect(116, 116, 8, 8, RGB565(255, 0, 255));
    lcd_fill_rect(0, 0, 4, 4, RGB565(0, 255, 0));
    lcd_fill_rect(LCD_WIDTH - 4, 0, 4, 4, RGB565(0, 255, 0));
}

void app_main(void)
{
    ESP_LOGI(TAG, "电子吧唧 E-Badge 固件启动");
    lcd_init();
    draw_test_pattern();
    ESP_LOGI(TAG, "测试图案已显示：八色条 + 中心标记 + 角标");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
