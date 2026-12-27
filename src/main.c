// Модуль 3.5 — Домашнє завдання: потенціометр керує сервоприводом 1:1
//
// Потенціометр -> АЦП -> кут ручки -> обрізання до спільного діапазону -> PWM 50 Гц -> SG90.
// Повернув ручку на 30° — вал сервоприводу теж повернувся на 30°.
//
// Схема:
//   потенціометр: лівий вивід — GND, середній — GPIO4, правий — 3V3
//   SG90: помаранчевий — GPIO18, червоний — «+» окремого живлення 5 В, коричневий — GND
//   GND живлення сервоприводу і GND плати з'єднані між собою

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "driver/ledc.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "HW_3_5";

// ---------------- Калібрування: підібрати під свої деталі ----------------
#define POT_TRAVEL_DEG      270.0f          // повний хід ручки потенціометра
#define POT_FULL_MV         3300.0f         // напруга на крайніх виводах потенціометра

#define SERVO_TRAVEL_DEG    180.0f          // повний хід валу сервоприводу
#define SERVO_MIN_US        544             // імпульс для одного крайнього положення
#define SERVO_MAX_US        2400            // імпульс для другого крайнього положення
#define SERVO_REVERSE       1               // 1 — довший імпульс крутить вал вліво; якщо вал
                                            // іде назустріч ручці, змінити на 0

// ---------------- Піни і PWM ----------------
#define POT_CHANNEL         ADC_CHANNEL_3   // GPIO4
#define SERVO_GPIO          18

#define SERVO_MODE          LEDC_LOW_SPEED_MODE
#define SERVO_TIMER         LEDC_TIMER_0
#define SERVO_CHANNEL       LEDC_CHANNEL_0
#define SERVO_FREQ_HZ       50              // період 20 мс
#define SERVO_PERIOD_US     (1000000 / SERVO_FREQ_HZ)
#define SERVO_RES           LEDC_TIMER_14_BIT
#define SERVO_FULL          (1 << 14)       // 16384 рівні, один крок ≈ 1,2 мкс

// ---------------- Керування ----------------
#define ADC_SAMPLES         32              // усереднення, щоб вал не тремтів
#define HYSTERESIS_DEG      0.5f            // менші зміни вважаємо шумом
#define CONTROL_PERIOD_MS   20              // один період PWM
#define REPORT_PERIOD_MS    200

// Спільна частина двох діапазонів: далі неї серво фізично не може повторити ручку.
#define USED_TRAVEL_DEG     (POT_TRAVEL_DEG < SERVO_TRAVEL_DEG ? POT_TRAVEL_DEG : SERVO_TRAVEL_DEG)

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;

// ---------------- Перерахунки ----------------
// Кут ручки від крайнього лівого положення.
static float pot_mv_to_deg(float mv)
{
    return mv / POT_FULL_MV * POT_TRAVEL_DEG;
}

// Масштаб не змінюється (1:1), зайве просто обрізається.
static float clip_to_used_range(float deg)
{
    if (deg < 0.0f) {
        return 0.0f;
    }
    return deg > USED_TRAVEL_DEG ? USED_TRAVEL_DEG : deg;
}

static uint32_t servo_deg_to_us(float deg)
{
    const float offset = deg / SERVO_TRAVEL_DEG * (SERVO_MAX_US - SERVO_MIN_US);
    return (uint32_t)lroundf(SERVO_REVERSE ? SERVO_MAX_US - offset : SERVO_MIN_US + offset);
}

static uint32_t us_to_duty(uint32_t pulse_us)
{
    return (pulse_us * SERVO_FULL + SERVO_PERIOD_US / 2) / SERVO_PERIOD_US;
}

// ---------------- Потенціометр ----------------
static void pot_init(void)
{
    const adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc));

    const adc_oneshot_chan_cfg_t chan_cfg = {
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, POT_CHANNEL, &chan_cfg));

    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id  = ADC_UNIT_1,
        .chan     = POT_CHANNEL,
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali));
}

static float pot_read_deg(void)
{
    int sum_mv = 0;
    for (int i = 0; i < ADC_SAMPLES; i++) {
        int mv = 0;
        ESP_ERROR_CHECK(adc_oneshot_get_calibrated_result(s_adc, s_cali, POT_CHANNEL, &mv));
        sum_mv += mv;
    }
    return pot_mv_to_deg((float)sum_mv / ADC_SAMPLES);
}

// ---------------- Сервопривід ----------------
// Стартуємо одразу з кута ручки, щоб вал не робив зайвого ривка.
static void servo_init(float start_deg)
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
        .duty       = us_to_duty(servo_deg_to_us(start_deg)),
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_cfg));
}

static void servo_write_deg(float deg)
{
    ESP_ERROR_CHECK(ledc_set_duty(SERVO_MODE, SERVO_CHANNEL, us_to_duty(servo_deg_to_us(deg))));
    ESP_ERROR_CHECK(ledc_update_duty(SERVO_MODE, SERVO_CHANNEL));
}

// ---------------- main ----------------
void app_main(void)
{
    pot_init();

    float pot_deg = pot_read_deg();
    float servo_deg = clip_to_used_range(pot_deg);
    servo_init(servo_deg);

    ESP_LOGI(TAG, "ручка 0–%.0f°, серво 0–%.0f°, спільний діапазон 0–%.0f°",
             POT_TRAVEL_DEG, SERVO_TRAVEL_DEG, USED_TRAVEL_DEG);

    int since_report_ms = 0;
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        pot_deg = pot_read_deg();
        const float target = clip_to_used_range(pot_deg);

        // Крайні положення приймаємо завжди, решту — лише коли зміна більша за шум.
        const bool at_edge = target <= 0.0f || target >= USED_TRAVEL_DEG;
        if (at_edge || fabsf(target - servo_deg) >= HYSTERESIS_DEG) {
            servo_deg = target;
            servo_write_deg(servo_deg);
        }

        since_report_ms += CONTROL_PERIOD_MS;
        if (since_report_ms >= REPORT_PERIOD_MS) {
            since_report_ms = 0;
            ESP_LOGI(TAG, "від крайнього лівого: %5.1f° | ручка: %5.1f° | імпульс: %4u мкс%s",
                     servo_deg, pot_deg, (unsigned)servo_deg_to_us(servo_deg),
                     pot_deg > USED_TRAVEL_DEG ? " | обрізано" : "");
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(CONTROL_PERIOD_MS));
    }
}
