// Модуль 3.1 — Домашнє завдання: Simple Moving Average (SMA) + гістерезис
//
// LDR у подільнику напруги -> ADC1 (oneshot) -> SMA-фільтр -> два пороги -> LED.
// Темно -> LED вмикається, світло -> вимикається, без мерехтіння.
//
// Схема подільника (див. ../wiring.svg):
//   3V3 --- LDR ---+--- 10 кОм --- GND
//                  |
//                ADC1 CH6 (GPIO7 на ESP32-S3 / GPIO34 на класичному ESP32)
// Темно -> опір LDR росте -> напруга у вузлі падає -> raw менше.

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_err.h"
#include "esp_log.h"

// ---------------- Налаштування ----------------
#define LDR_ADC_UNIT        ADC_UNIT_1      // ADC1 — не конфліктує з Wi-Fi (ADC2 конфліктує)
#define LDR_ADC_CHANNEL     ADC_CHANNEL_6   // ESP32-S3: GPIO7, класичний ESP32: GPIO34
#define LDR_ADC_ATTEN       ADC_ATTEN_DB_12 // повний діапазон входу (~0..3.1 В)
#define LED_GPIO            GPIO_NUM_5

#define SAMPLE_PERIOD_MS    20              // період дискретизації: 20 мс = 50 Гц
#define SMA_WINDOW          32              // вікно SMA: 32 * 20 мс = 0.64 с історії

// Гістерезис: два пороги (у "сирих" одиницях ADC, 0..4095).
// Між ними — "мертва зона", в якій стан LED не змінюється.
#define THRESHOLD_DARK      1500            // SMA < 1500  -> темно  -> LED ON
#define THRESHOLD_LIGHT     1800            // SMA > 1800  -> світло -> LED OFF

#define LOG_EVERY_N         10              // друкувати лог кожен 10-й замір (~5 разів/с)

static const char *TAG = "HW_3_1";

// ---------------- SMA (кільцевий буфер + біжуча сума) ----------------
// Замість того щоб щоразу сумувати всі N значень (O(N)), тримаємо суму:
// новий елемент додаємо, найстаріший — віднімаємо. Кожен крок — O(1).
typedef struct {
    int      buf[SMA_WINDOW];
    int      index;   // куди писати наступне значення
    int      count;   // скільки значень уже накопичено (<= SMA_WINDOW)
    int32_t  sum;     // сума значень у буфері (max 32 * 4095 — влазить в int32)
} sma_t;

static void sma_init(sma_t *f)
{
    *f = (sma_t){0};
}

static int sma_update(sma_t *f, int sample)
{
    if (f->count == SMA_WINDOW) {
        f->sum -= f->buf[f->index];   // вікно повне — викидаємо найстаріше значення
    } else {
        f->count++;                   // ще "розганяємось": ділимо на фактичну кількість
    }
    f->buf[f->index] = sample;
    f->sum += sample;
    f->index = (f->index + 1) % SMA_WINDOW;

    return (int)(f->sum / f->count);
}

static bool sma_is_full(const sma_t *f)
{
    return f->count == SMA_WINDOW;
}

// ---------------- Калібрування ADC (лише для друку мВ у лог) ----------------
// Класичний ESP32 підтримує line fitting, ESP32-S3/C3 — curve fitting.
// Перевіряємо макросами, щоб код компілювався на обох чипах.
static bool adc_calibration_init(adc_cali_handle_t *out)
{
    esp_err_t ret = ESP_ERR_NOT_SUPPORTED;
    *out = NULL;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cfg = {
        .unit_id  = LDR_ADC_UNIT,
        .chan     = LDR_ADC_CHANNEL,
        .atten    = LDR_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ret = adc_cali_create_scheme_curve_fitting(&cfg, out);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cfg = {
        .unit_id  = LDR_ADC_UNIT,
        .atten    = LDR_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ret = adc_cali_create_scheme_line_fitting(&cfg, out);
#endif

    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Калібрування недоступне (%s) — мВ не друкуємо", esp_err_to_name(ret));
        *out = NULL;
        return false;
    }
    return true;
}

// ---------------- main ----------------
void app_main(void)
{
    // --- LED ---
    gpio_config_t led_conf = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_conf));
    gpio_set_level(LED_GPIO, 0);

    // --- ADC1, режим oneshot ---
    adc_oneshot_unit_handle_t adc1 = NULL;
    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = LDR_ADC_UNIT };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc1));

    // Порядок полів — як у структурі (atten, потім bitwidth), інакше IntelliSense
    // у режимі C++ свариться "out-of-order initializers".
    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten    = LDR_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,   // 12 біт -> 0..4095
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1, LDR_ADC_CHANNEL, &chan_cfg));

    int gpio_num = -1;
    adc_oneshot_channel_to_io(LDR_ADC_UNIT, LDR_ADC_CHANNEL, &gpio_num);
    ESP_LOGI(TAG, "LDR: ADC1 CH%d = GPIO%d, LED: GPIO%d", LDR_ADC_CHANNEL, gpio_num, LED_GPIO);
    ESP_LOGI(TAG, "SMA window=%d, period=%d ms, пороги: ON<%d, OFF>%d",
             SMA_WINDOW, SAMPLE_PERIOD_MS, THRESHOLD_DARK, THRESHOLD_LIGHT);

    adc_cali_handle_t cali = NULL;
    const bool cali_ok = adc_calibration_init(&cali);

    sma_t sma;
    sma_init(&sma);

    bool led_on = false;
    uint32_t n = 0;
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        // vTaskDelayUntil тримає рівний період дискретизації (на відміну від
        // vTaskDelay, де до паузи додається ще й час виконання тіла циклу).
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SAMPLE_PERIOD_MS));

        int raw = 0;
        esp_err_t err = adc_oneshot_read(adc1, LDR_ADC_CHANNEL, &raw);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "adc_oneshot_read: %s", esp_err_to_name(err));
            continue;                        // поганий замір у фільтр не пускаємо
        }

        const int filtered = sma_update(&sma, raw);

        // Поки вікно не заповнене, середнє ще "неповноцінне" — рішень не приймаємо.
        if (sma_is_full(&sma)) {
            // --- гістерезис ---
            if (!led_on && filtered < THRESHOLD_DARK) {
                led_on = true;               // стало темно
                ESP_LOGI(TAG, ">>> Темно (SMA=%d) — LED ON", filtered);
            } else if (led_on && filtered > THRESHOLD_LIGHT) {
                led_on = false;              // стало світло
                ESP_LOGI(TAG, ">>> Світло (SMA=%d) — LED OFF", filtered);
            }
            gpio_set_level(LED_GPIO, led_on ? 1 : 0);
        }

        // Лог у форматі, зручному для порівняння "сирого" і відфільтрованого сигналу.
        if (++n % LOG_EVERY_N == 0) {
            int mv = -1;
            if (cali_ok) {
                adc_cali_raw_to_voltage(cali, filtered, &mv);
            }
            ESP_LOGI(TAG, "raw=%4d  sma=%4d  (%4d mV)  led=%s%s",
                     raw, filtered, mv, led_on ? "ON " : "off",
                     sma_is_full(&sma) ? "" : "  [warm-up]");
        }
    }
}
