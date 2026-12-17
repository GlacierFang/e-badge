#include "input.h"
#include "hal/board.h"

#include "driver/gpio.h"
#include "esp_timer.h"

#define DEBOUNCE_MS   20
#define DOUBLE_MS    300
#define LONG_MS      600

static int  s_pressed = 0;
static int  s_stable = 0;
static int  s_raw = 1;
static uint32_t s_raw_at = 0;
static uint32_t s_press_at = 0;
static uint32_t s_last_click_at = 0;
static int  s_pending_single = 0;

void input_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PIN_BUTTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&io);
    s_raw = gpio_get_level(PIN_BUTTON);
    s_stable = s_raw;
}

input_event_t input_poll(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    int level = gpio_get_level(PIN_BUTTON);
    int pressed = (level == 0);

    if (pressed != s_raw) {
        s_raw = pressed;
        s_raw_at = now;
    }
    /* 消抖：稳定 20ms 才认 */
    if (s_raw != s_stable && now - s_raw_at >= DEBOUNCE_MS) {
        s_stable = s_raw;
        if (s_stable) {
            /* 松开 */
            uint32_t dur = now - s_press_at;
            if (dur >= LONG_MS) {
                s_pending_single = 0;
                return EV_LONG;
            }
            if (now - s_last_click_at < DOUBLE_MS) {
                s_last_click_at = 0;
                s_pending_single = 0;
                return EV_DOUBLE;
            }
            s_last_click_at = now;
            s_pending_single = 1;
        } else {
            /* 按下 */
            s_press_at = now;
        }
    }
    /* 单击延后到双击窗口结束才发 */
    if (s_pending_single && now - s_last_click_at >= DOUBLE_MS) {
        s_pending_single = 0;
        return EV_CLICK;
    }
    return EV_NONE;
}
