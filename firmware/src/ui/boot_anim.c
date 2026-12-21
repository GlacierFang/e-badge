/* 开机动画：圆环脉冲 + App 图标放大 + 「小徽章」文字
 * 规格（2026-12-19 用户定）：方案 b、时长 3 秒、素材 app_icon（128×128）、文字「小徽章」。
 * 任意按键跳过；只在冷启动播一次。
 */
#include "boot_anim.h"
#include "gfx/gfx.h"
#include "ui/input.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BOOT_ANIM_MS   3000
#define BOOT_FRAME_MS  33

void boot_anim_run(void)
{
    uint32_t t0 = (uint32_t)(esp_timer_get_time() / 1000);
    for (;;) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        uint32_t el = now - t0;
        if (el >= BOOT_ANIM_MS) break;
        if (input_poll() != EV_NONE) break;   /* 任意按键跳过 */

        gfx_clear(COL_BG);

        /* 圆环脉冲：每 1 秒一轮，半径 12 -> 104；后面拖两三个残影环（越来越淡） */
        for (int k = 0; k < 4; k++) {
            int el_k = (int)el - k * 160;          /* 每一环滞后 160ms */
            if (el_k < 0) continue;
            int r = 12 + el_k * 92 / 700;
            if (r > 104) r = 104;
            int fade = 100 - k * 25;                /* 100% / 75% / 50% / 25% */
            if (fade <= 0) continue;
            uint16_t c = gfx_color((uint8_t)(0xFF * fade / 100),
                                   (uint8_t)(0xC2 * fade / 100),
                                   (uint8_t)(0x4B * fade / 100));
            gfx_ring(120, 120, r, 3, c);
        }

        /* 图标：前 500ms 从 70% 放大到 100% */
        int ip = el < 500 ? (int)el : 500;
        int pct = 70 + ip * 30 / 500;
        gfx_draw_res_scaled("bitmap_app_icon", 120, 120, pct);

        /* 文字：0.3 秒后出现 */
        if (el >= 300) gfx_text_cjk_center(200, "小徽章", gfx_pal_fg());

        gfx_flush();
        vTaskDelay(pdMS_TO_TICKS(BOOT_FRAME_MS));
    }
}
