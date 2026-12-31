// Модуль 2.3. Superloop: три світлодіоди з незалежними інтервалами.
// Без delay() і без while() для очікування часу: час лише порівнюється з millis().

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"

#define REPORT_INTERVAL_MS 5000
#define LOOP_TIMEOUT_MS    5000

static const char *TAG = "HW_2_3";

// Одна незалежна задача: свій пін, свій інтервал, свій відлік часу.
typedef struct {
    gpio_num_t pin;
    uint32_t interval_ms;
    uint32_t last_toggle_ms;
    uint32_t toggles;   // перемикань від останнього звіту
    bool is_on;
} led_task_t;

static led_task_t s_leds[] = {
    { .pin = GPIO_NUM_7,  .interval_ms = 200 },
    { .pin = GPIO_NUM_15, .interval_ms = 500 },
    { .pin = GPIO_NUM_16, .interval_ms = 1000 },
};
#define LED_COUNT (sizeof(s_leds) / sizeof(s_leds[0]))

static uint32_t s_last_report_ms;
static uint32_t s_loop_passes;

// Час від старту в мілісекундах, як millis() в Arduino.
static uint32_t millis(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// true, якщо інтервал минув. Ніколи не чекає.
// Відлік зсувається рівно на інтервал, тому похибка не накопичується.
static bool interval_elapsed(uint32_t now, uint32_t *last, uint32_t interval)
{
    if (now - *last < interval) {
        return false;
    }
    *last += interval;
    return true;
}

static void update_led(led_task_t *led, uint32_t now)
{
    if (!interval_elapsed(now, &led->last_toggle_ms, led->interval_ms)) {
        return;
    }
    led->is_on = !led->is_on;
    led->toggles++;
    gpio_set_level(led->pin, led->is_on);
}

// Четверта незалежна задача: раз на 5 с показує, скільки разів перемкнувся кожен LED.
static void update_report(uint32_t now)
{
    if (!interval_elapsed(now, &s_last_report_ms, REPORT_INTERVAL_MS)) {
        return;
    }
    ESP_LOGI(TAG, "за 5 с перемикань: LED1=%lu, LED2=%lu, LED3=%lu; проходів циклу: %lu",
             (unsigned long)s_leds[0].toggles, (unsigned long)s_leds[1].toggles,
             (unsigned long)s_leds[2].toggles, (unsigned long)s_loop_passes);
    for (size_t i = 0; i < LED_COUNT; i++) {
        s_leds[i].toggles = 0;
    }
    s_loop_passes = 0;
}

// Superloop навмисно не засинає, тому системна задача IDLE не отримує часу,
// і watchdog вважав би це зависанням. Замість IDLE він стежить за самим циклом.
static void watchdog_setup(void)
{
    const esp_task_wdt_config_t config = {
        .timeout_ms = LOOP_TIMEOUT_MS,
        .idle_core_mask = 0,
        .trigger_panic = false,
    };
    ESP_ERROR_CHECK(esp_task_wdt_reconfigure(&config));
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
}

static void setup(void)
{
    uint64_t pins = 0;
    for (size_t i = 0; i < LED_COUNT; i++) {
        pins |= 1ULL << s_leds[i].pin;
    }
    const gpio_config_t io = {
        .pin_bit_mask = pins,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    watchdog_setup();

    ESP_LOGI(TAG, "старт: LED1=200 мс, LED2=500 мс, LED3=1000 мс");

    // Усі задачі починають відлік з одного моменту.
    const uint32_t now = millis();
    for (size_t i = 0; i < LED_COUNT; i++) {
        gpio_set_level(s_leds[i].pin, 0);
        s_leds[i].last_toggle_ms = now;
    }
    s_last_report_ms = now;
}

static void loop(void)
{
    const uint32_t now = millis();

    for (size_t i = 0; i < LED_COUNT; i++) {
        update_led(&s_leds[i], now);
    }
    s_loop_passes++;
    update_report(now);

    esp_task_wdt_reset();
}

void app_main(void)
{
    setup();
    while (true) {
        loop();
    }
}
