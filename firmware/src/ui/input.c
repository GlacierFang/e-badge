#include "input.h"
#include "key_sm.h"
#include "hal/board.h"

#include "driver/gpio.h"
#include "esp_timer.h"

static key_sm_t s_sm;

void input_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PIN_BUTTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&io);
    key_sm_init(&s_sm, gpio_get_level(PIN_BUTTON));
}

input_event_t input_poll(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    int level = gpio_get_level(PIN_BUTTON);
    switch (key_sm_feed(&s_sm, level, now)) {
        case KEY_EV_CLICK:  return EV_CLICK;
        case KEY_EV_DOUBLE: return EV_DOUBLE;
        case KEY_EV_LONG:   return EV_LONG;
        case KEY_EV_LATE_DOUBLE: return EV_LATE_DOUBLE;
        default:            return EV_NONE;
    }
}
