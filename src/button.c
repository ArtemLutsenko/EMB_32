#include "button.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_err.h"

#include "config.h"

#define DEBOUNCE_MS     30
#define LONG_PRESS_MS   800

static bool s_pressed;          // стан після захисту від брязкоту
static bool s_long_reported;
static int  s_unstable_ms;      // як довго пін не збігається з s_pressed
static int  s_held_ms;

void button_init(void)
{
    const gpio_config_t pin = {
        .pin_bit_mask = 1ULL << ENCODER_SW_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,     // натиснута кнопка замикає пін на GND
    };
    ESP_ERROR_CHECK(gpio_config(&pin));
}

button_event_t button_poll(void)
{
    const bool raw_pressed = gpio_get_level(ENCODER_SW_GPIO) == 0;

    s_unstable_ms = (raw_pressed == s_pressed) ? 0 : s_unstable_ms + LOOP_PERIOD_MS;
    if (s_unstable_ms >= DEBOUNCE_MS) {
        s_unstable_ms = 0;
        s_pressed = raw_pressed;
        if (s_pressed) {
            s_held_ms = 0;
            s_long_reported = false;
        } else if (!s_long_reported) {
            return BUTTON_CLICK;
        }
    }

    if (s_pressed && !s_long_reported) {
        s_held_ms += LOOP_PERIOD_MS;
        if (s_held_ms >= LONG_PRESS_MS) {
            s_long_reported = true;
            return BUTTON_LONG_PRESS;
        }
    }
    return BUTTON_NONE;
}
