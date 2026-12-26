/*
 * Модуль 3.3 — PWM: два потенціометри незалежно керують LED і TT-мотором.
 * ESP32-S3, ESP-IDF (PlatformIO, framework = espidf).
 *
 * GPIO4 — RP1 (яскравість LED)      GPIO6 — R1 220 Ом — LED — GND
 * GPIO5 — RP2 (швидкість мотора)    GPIO7 — 1 кОм — база 2N2222A (ключ мотора)
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "driver/ledc.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "pwm";

#define POT_LED_CH      ADC_CHANNEL_3   // GPIO4
#define POT_MOTOR_CH    ADC_CHANNEL_4   // GPIO5
#define PWM_LED_GPIO    6
#define PWM_MOTOR_GPIO  7

#define LED_FREQ_HZ     5000
#define LED_RES         LEDC_TIMER_12_BIT
#define LED_FULL        (1 << 12)       // 100 % = 2^12
#define MOTOR_FREQ_HZ   1000
#define MOTOR_RES       LEDC_TIMER_10_BIT
#define MOTOR_FULL      (1 << 10)       // 100 % = 2^10

// ПІДІБРАТИ ПІД СВІЙ МОТОР: найменше заповнення, з якого він упевнено рушає.
#define MOTOR_MIN_DUTY  (MOTOR_FULL * 35 / 100)
#define MOTOR_RAMP_STEP 10              // за 10 мс: 0 -> 100 % приблизно за 1 с

#define POT_ZERO_MV     60              // нижче — гарантований нуль
#define POT_FULL_MV     2900            // межа ефективного діапазону ADC при 12 дБ
#define ADC_SAMPLES     8

#define CONTROL_PERIOD_MS 10
#define REPORT_PERIOD_MS  500

static adc_oneshot_unit_handle_t adc_unit;
static adc_cali_handle_t cali_led;
static adc_cali_handle_t cali_motor;

static void pwm_init(ledc_timer_t timer, ledc_channel_t channel, int gpio,
                     uint32_t freq_hz, ledc_timer_bit_t resolution)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = resolution,
        .timer_num = timer,
        .freq_hz = freq_hz,
        .clk_cfg = LEDC_USE_XTAL_CLK,   // обидва таймери мають спільне джерело
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    const ledc_channel_config_t channel_cfg = {
        .gpio_num = gpio,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = channel,
        .timer_sel = timer,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_cfg));
}

static void pwm_write(ledc_channel_t channel, int duty)
{
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, channel));
}

static void pot_init(adc_channel_t channel, adc_cali_handle_t *cali)
{
    const adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_unit, channel, &chan_cfg));

    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .chan = channel,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&cali_cfg, cali));
}

// Середнє з кількох відліків, мВ. У разі помилки ADC — 0, тобто вихід вимикається.
static int pot_read_mv(adc_channel_t channel, adc_cali_handle_t cali)
{
    int sum = 0;
    for (int i = 0; i < ADC_SAMPLES; i++) {
        int mv = 0;
        if (adc_oneshot_get_calibrated_result(adc_unit, cali, channel, &mv) != ESP_OK) {
            return 0;
        }
        sum += mv;
    }
    return sum / ADC_SAMPLES;
}

static int smooth(int previous, int sample)
{
    const int delta = sample - previous;
    return abs(delta) < 8 ? sample : previous + delta / 8;
}

static int pot_to_duty(int mv, int min_duty, int max_duty)
{
    if (mv <= POT_ZERO_MV) {
        return 0;
    }
    if (mv > POT_FULL_MV) {
        mv = POT_FULL_MV;
    }
    return min_duty + (max_duty - min_duty) * (mv - POT_ZERO_MV) / (POT_FULL_MV - POT_ZERO_MV);
}

void app_main(void)
{
    // Спершу PWM із нульовим заповненням, щоб мотор стояв.
    pwm_init(LEDC_TIMER_0, LEDC_CHANNEL_0, PWM_MOTOR_GPIO, MOTOR_FREQ_HZ, MOTOR_RES);
    pwm_init(LEDC_TIMER_1, LEDC_CHANNEL_1, PWM_LED_GPIO, LED_FREQ_HZ, LED_RES);

    const adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc_unit));
    pot_init(POT_LED_CH, &cali_led);
    pot_init(POT_MOTOR_CH, &cali_motor);

    int led_mv = 0;
    int motor_mv = 0;
    int motor_duty = 0;
    int since_report_ms = 0;
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        led_mv = smooth(led_mv, pot_read_mv(POT_LED_CH, cali_led));
        const int led_duty = pot_to_duty(led_mv, 0, LED_FULL);
        pwm_write(LEDC_CHANNEL_1, led_duty);

        motor_mv = smooth(motor_mv, pot_read_mv(POT_MOTOR_CH, cali_motor));
        const int target = pot_to_duty(motor_mv, MOTOR_MIN_DUTY, MOTOR_FULL);
        // Вгору — плавно (менший пусковий струм), вниз — одразу.
        if (target > motor_duty + MOTOR_RAMP_STEP) {
            motor_duty += MOTOR_RAMP_STEP;
        } else {
            motor_duty = target;
        }
        pwm_write(LEDC_CHANNEL_0, motor_duty);

        since_report_ms += CONTROL_PERIOD_MS;
        if (since_report_ms >= REPORT_PERIOD_MS) {
            since_report_ms = 0;
            ESP_LOGI(TAG, "LED: %4d mV %3d%% | Motor: %4d mV %3d%%",
                     led_mv, led_duty * 100 / LED_FULL,
                     motor_mv, motor_duty * 100 / MOTOR_FULL);
        }

        // Віддає процесор іншим задачам, період лишається сталим.
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(CONTROL_PERIOD_MS));
    }
}
