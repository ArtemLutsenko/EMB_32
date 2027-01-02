// Модуль 4.2. I2C: OLED-дисплей SSD1306 показує мордочку кота, яка кліпає.

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "face.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oled.h"

#define PIN_SDA   GPIO_NUM_8
#define PIN_SCL   GPIO_NUM_9
#define BUS_HZ    100000
#define PROBE_MS  50

#define STEP_MS         200         // крок головного циклу
#define BLINK_PERIOD_MS 3000        // мордочка кліпає раз на 3 с
#define SEARCH_MS       1000        // як часто шукати від'єднаний дисплей

static const char *TAG = "HW_4_2";

static const uint8_t OLED_ADDRESSES[] = { 0x3C, 0x3D };     // залежить від SA0 на модулі

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_oled;      // NULL, доки дисплей не знайдено

static void bus_setup(void)
{
    const i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&config, &s_bus));
}

static void scan_bus(void)
{
    int found = 0;
    ESP_LOGI(TAG, "сканую шину: SDA=GPIO%d, SCL=GPIO%d", PIN_SDA, PIN_SCL);
    for (uint8_t address = 0x08; address <= 0x77; address++) {
        if (i2c_master_probe(s_bus, address, PROBE_MS) == ESP_OK) {
            ESP_LOGI(TAG, "  знайдено пристрій 0x%02X", address);
            found++;
        }
    }
    if (found == 0) {
        ESP_LOGW(TAG, "  нікого немає: перевір GND, живлення, SDA і SCL");
    }
}

static void oled_lost(void)
{
    ESP_LOGW(TAG, "OLED перестав відповідати, шукаю знову");
    i2c_master_bus_rm_device(s_oled);
    s_oled = NULL;
}

static void oled_find(void)
{
    for (size_t i = 0; i < sizeof(OLED_ADDRESSES); i++) {
        const i2c_device_config_t config = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = OLED_ADDRESSES[i],
            .scl_speed_hz = BUS_HZ,
        };
        if (i2c_master_probe(s_bus, config.device_address, PROBE_MS) != ESP_OK) {
            continue;
        }
        ESP_ERROR_CHECK(i2c_master_bus_add_device(s_bus, &config, &s_oled));
        if (oled_init(s_oled) == ESP_OK) {
            ESP_LOGI(TAG, "OLED працює, адреса 0x%02X", config.device_address);
        } else {
            oled_lost();
        }
        return;
    }
}

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(200));     // дисплей встигає ввімкнутися
    bus_setup();
    scan_bus();

    TickType_t wake = xTaskGetTickCount();
    for (uint32_t time_ms = 0;; time_ms += STEP_MS) {
        if (s_oled == NULL && time_ms % SEARCH_MS == 0) {
            oled_find();
        }
        if (s_oled != NULL) {
            const bool blink = time_ms % BLINK_PERIOD_MS == BLINK_PERIOD_MS - STEP_MS;
            face_draw(!blink);
            if (oled_show(s_oled) != ESP_OK) {
                oled_lost();
            }
        }
        // Кадр передається близько 90 мс, DelayUntil враховує це і тримає рівний крок.
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(STEP_MS));
    }
}
