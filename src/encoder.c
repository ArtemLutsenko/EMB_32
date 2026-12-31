#include "encoder.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "esp_err.h"

#include "config.h"

#define COUNTS_PER_STEP     4       // фронтів на одне клацання; якщо крок раз на два клацання — 2
#define ENCODER_REVERSE     0       // 1 — якщо напрямок виявився протилежним
#define COUNT_LIMIT         1000    // на межі драйвер сам додає значення до накопиченого
#define GLITCH_NS           1000

static pcnt_unit_handle_t s_unit;
static int s_handled_count;         // частина лічильника, яку вже віддано програмі

// Лічильник рахує всі фронти CLK і DT. Рівень другого виводу задає напрямок,
// тому брязкіт одного контакту дає +1 і одразу −1, тобто нуль.
static void add_channel(int edge_gpio, int level_gpio,
                        pcnt_channel_edge_action_t on_rise, pcnt_channel_edge_action_t on_fall)
{
    const pcnt_chan_config_t cfg = { .edge_gpio_num = edge_gpio, .level_gpio_num = level_gpio };
    pcnt_channel_handle_t channel = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(s_unit, &cfg, &channel));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(channel, on_rise, on_fall));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(channel, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                                  PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
}

void encoder_init(void)
{
    const gpio_config_t pins = {
        .pin_bit_mask = (1ULL << ENCODER_CLK_GPIO) | (1ULL << ENCODER_DT_GPIO),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&pins));

    const pcnt_unit_config_t unit_cfg = {
        .low_limit         = -COUNT_LIMIT,
        .high_limit        = COUNT_LIMIT,
        .flags.accum_count = true,
    };
    ESP_ERROR_CHECK(pcnt_new_unit(&unit_cfg, &s_unit));

    const pcnt_glitch_filter_config_t filter_cfg = { .max_glitch_ns = GLITCH_NS };
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(s_unit, &filter_cfg));

    add_channel(ENCODER_CLK_GPIO, ENCODER_DT_GPIO,
                PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    add_channel(ENCODER_DT_GPIO, ENCODER_CLK_GPIO,
                PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE);

    // Точки спостереження на межах потрібні, щоб накопичення працювало.
    ESP_ERROR_CHECK(pcnt_unit_add_watch_point(s_unit, COUNT_LIMIT));
    ESP_ERROR_CHECK(pcnt_unit_add_watch_point(s_unit, -COUNT_LIMIT));

    ESP_ERROR_CHECK(pcnt_unit_enable(s_unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(s_unit));
    ESP_ERROR_CHECK(pcnt_unit_start(s_unit));
}

// Ручка стоїть на клацанні. У KY-040 обидва контакти тоді розімкнені (рівень 1);
// якщо на клацання припадає 2 фронти, буває і положення, де обидва замкнені.
static bool is_at_rest(void)
{
    const int clk = gpio_get_level(ENCODER_CLK_GPIO);
    const int dt = gpio_get_level(ENCODER_DT_GPIO);
    return clk == dt && (clk == 1 || COUNTS_PER_STEP == 2);
}

int encoder_read_steps(void)
{
    int count = 0;
    ESP_ERROR_CHECK(pcnt_unit_get_count(s_unit, &count));

    const int delta = count - s_handled_count;
    int steps;
    if (is_at_rest()) {
        // Округлюємо до цілого клацання і забуваємо залишок. Інакше один загублений фронт
        // зсунув би відлік назавжди, і після кожного розвороту зникало б перше клацання.
        const int half = delta >= 0 ? COUNTS_PER_STEP / 2 : -COUNTS_PER_STEP / 2;
        steps = (delta + half) / COUNTS_PER_STEP;
        s_handled_count = count;
    } else {
        // Ручка між клацаннями: віддаємо лише завершені, решта чекає.
        steps = delta / COUNTS_PER_STEP;
        s_handled_count += steps * COUNTS_PER_STEP;
    }
    return ENCODER_REVERSE ? -steps : steps;
}
