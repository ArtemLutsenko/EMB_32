// Модуль 3.2 — Домашнє завдання: калібрування даних з ADC
//
// Потенціометр (подільник напруги) -> ADC1 (oneshot) -> таблиця в серійну консоль:
//   RAW | напруга за формулою | напруга за каліброваним АЦП | похибка між ними.
//
// Схема:
//   3V3 ---[ потенціометр ~10 кОм ]--- GND
//                    |
//              GPIO4 (ADC1 CH3)

#include <stdio.h>
#include <stdbool.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_err.h"
#include "esp_log.h"

// ---------------- Налаштування ----------------
#define POT_ADC_UNIT        ADC_UNIT_1      // ADC1 не конфліктує з Wi-Fi
#define POT_ADC_CHANNEL     ADC_CHANNEL_3   // ESP32-S3: GPIO4
#define POT_ADC_ATTEN       ADC_ATTEN_DB_12 // найширший діапазон входу
#define POT_ADC_ATTEN_DB    12
#define POT_ADC_BITWIDTH    ADC_BITWIDTH_12 // 12 біт -> 0..4095
#define POT_ADC_BITS        12

#define ADC_MAX_RAW         ((1 << POT_ADC_BITS) - 1)
#define VREF_MV             3300.0f         // "наївна" опорна напруга для ручної формули

#define SAMPLE_PERIOD_MS    100             // один рядок таблиці кожні ~100 мс
#define SAMPLES_PER_POINT   16              // усереднення, щоб прибрати шум АЦП

static const char *TAG = "HW_3_2";

// ESP32-S3 підтримує калібрування curve fitting (коефіцієнти з eFuse).
static adc_cali_handle_t calibration_init(void)
{
    adc_cali_handle_t handle = NULL;
    const adc_cali_curve_fitting_config_t cfg = {
        .unit_id  = POT_ADC_UNIT,
        .chan     = POT_ADC_CHANNEL,
        .atten    = POT_ADC_ATTEN,
        .bitwidth = POT_ADC_BITWIDTH,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&cfg, &handle));
    return handle;
}

// Середнє з кількох замірів. false — якщо хоча б один замір не вдався.
static bool read_raw_averaged(adc_oneshot_unit_handle_t adc, int *out_raw)
{
    int sum = 0;
    for (int i = 0; i < SAMPLES_PER_POINT; i++) {
        int raw = 0;
        const esp_err_t err = adc_oneshot_read(adc, POT_ADC_CHANNEL, &raw);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "adc_oneshot_read: %s", esp_err_to_name(err));
            return false;
        }
        sum += raw;
    }
    *out_raw = (sum + SAMPLES_PER_POINT / 2) / SAMPLES_PER_POINT;
    return true;
}

// Ручний розрахунок: U = RAW * Vref / 4095. Нелінійність АЦП не враховано.
static float raw_to_mv_manual(int raw)
{
    return (float)raw * VREF_MV / (float)ADC_MAX_RAW;
}

static void print_table_header(int gpio_num)
{
    printf("\nGPIO%d | Vref = %.0f mV | attenuation = %d dB | resolution = %d bit (0..%d)\n\n",
           gpio_num, VREF_MV, POT_ADC_ATTEN_DB, POT_ADC_BITS, ADC_MAX_RAW);
    printf(" RAW   U_manual(mV)   U_cali(mV)   Error(%%)\n");
    printf("------------------------------------------\n");
}

void app_main(void)
{
    adc_oneshot_unit_handle_t adc = NULL;
    const adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = POT_ADC_UNIT };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc));

    const adc_oneshot_chan_cfg_t chan_cfg = {
        .atten    = POT_ADC_ATTEN,
        .bitwidth = POT_ADC_BITWIDTH,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, POT_ADC_CHANNEL, &chan_cfg));

    const adc_cali_handle_t cali = calibration_init();

    int gpio_num = -1;
    ESP_ERROR_CHECK(adc_oneshot_channel_to_io(POT_ADC_UNIT, POT_ADC_CHANNEL, &gpio_num));
    print_table_header(gpio_num);

    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SAMPLE_PERIOD_MS));

        int raw = 0;
        if (!read_raw_averaged(adc, &raw)) {
            continue;
        }

        int cali_mv = 0;
        ESP_ERROR_CHECK(adc_cali_raw_to_voltage(cali, raw, &cali_mv));
        const float manual_mv = raw_to_mv_manual(raw);

        if (cali_mv > 0) {
            const float error = fabsf(manual_mv - (float)cali_mv) / (float)cali_mv * 100.0f;
            printf("%4d   %12.1f   %10d   %8.2f\n", raw, manual_mv, cali_mv, error);
        } else {
            // Біля 0 мВ відносна похибка не має сенсу (ділення на нуль).
            printf("%4d   %12.1f   %10d   %8s\n", raw, manual_mv, cali_mv, "-");
        }
    }
}
