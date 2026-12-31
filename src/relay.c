#include "relay.h"

#include "driver/gpio.h"
#include "esp_err.h"

#include "config.h"

void relay_init(void)
{
    const gpio_config_t pin = {
        .pin_bit_mask = 1ULL << RELAY_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&pin));
    relay_set(false);
}

void relay_set(bool on)
{
    ESP_ERROR_CHECK(gpio_set_level(RELAY_GPIO, on));
}
