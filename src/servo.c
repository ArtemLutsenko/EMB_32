#include "servo.h"

#include <math.h>
#include <stdint.h>

#include "driver/ledc.h"
#include "esp_err.h"

#include "config.h"

// Калібрування свого сервоприводу (перевірене в уроці 3.5)
#define SERVO_MIN_US        544
#define SERVO_MAX_US        2400
#define SERVO_REVERSE       1           // 1 — довший імпульс крутить вал вліво

#define SERVO_MODE          LEDC_LOW_SPEED_MODE
#define SERVO_TIMER         LEDC_TIMER_0
#define SERVO_CHANNEL       LEDC_CHANNEL_0
#define SERVO_FREQ_HZ       50
#define SERVO_PERIOD_US     (1000000 / SERVO_FREQ_HZ)
#define SERVO_RES           LEDC_TIMER_14_BIT
#define SERVO_FULL          (1 << 14)   // один крок ≈ 1,2 мкс

static uint32_t deg_to_duty(float deg)
{
    deg = fminf(fmaxf(deg, 0.0f), SERVO_TRAVEL_DEG);
    const float offset_us = deg / SERVO_TRAVEL_DEG * (SERVO_MAX_US - SERVO_MIN_US);
    const float pulse_us = SERVO_REVERSE ? SERVO_MAX_US - offset_us : SERVO_MIN_US + offset_us;
    return (uint32_t)lroundf(pulse_us * SERVO_FULL / SERVO_PERIOD_US);
}

void servo_init(float start_deg)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode      = SERVO_MODE,
        .duty_resolution = SERVO_RES,
        .timer_num       = SERVO_TIMER,
        .freq_hz         = SERVO_FREQ_HZ,
        .clk_cfg         = LEDC_USE_XTAL_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    const ledc_channel_config_t channel_cfg = {
        .gpio_num   = SERVO_GPIO,
        .speed_mode = SERVO_MODE,
        .channel    = SERVO_CHANNEL,
        .timer_sel  = SERVO_TIMER,
        .duty       = deg_to_duty(start_deg),
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_cfg));
}

void servo_write_deg(float deg)
{
    ESP_ERROR_CHECK(ledc_set_duty(SERVO_MODE, SERVO_CHANNEL, deg_to_duty(deg)));
    ESP_ERROR_CHECK(ledc_update_duty(SERVO_MODE, SERVO_CHANNEL));
}
