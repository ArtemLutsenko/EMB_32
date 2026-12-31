// Модуль 4.1 — UART між мікроконтролерами, сторона ESP32-S3.
//
//   кнопка натиснута        -> байт 'T' на STM32
//   від STM32 прийшов 'T'   -> LED змінює стан
//
// UART1, 9600 8N1: GPIO17 (TX) -> PA3 STM32, GPIO18 (RX) <- PA2 STM32, GND — GND.

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "HW_4_1";

#define BUTTON_GPIO         GPIO_NUM_6      // кнопка замикає пін на GND
#define LED_GPIO            GPIO_NUM_16     // GPIO16 — 220 Ом — LED — GND

#define LINK_UART           UART_NUM_1
#define LINK_TX_GPIO        GPIO_NUM_17
#define LINK_RX_GPIO        GPIO_NUM_18
#define LINK_BAUD_RATE      9600            // має збігатися з USART2 на STM32
#define LINK_RX_BUFFER      256             // драйвер вимагає більше за апаратні 128 байт

#define CMD_TOGGLE_LED      'T'             // та сама команда, що в прошивці STM32

#define LOOP_PERIOD_MS      10
#define DEBOUNCE_MS         30

static void gpio_setup(void)
{
    const gpio_config_t button_cfg = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button_cfg));

    const gpio_config_t led_cfg = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_cfg));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));
}

static void link_setup(void)
{
    const uart_config_t uart_cfg = {
        .baud_rate  = LINK_BAUD_RATE,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(LINK_UART, LINK_RX_BUFFER, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LINK_UART, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(LINK_UART, LINK_TX_GPIO, LINK_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

// true один раз на кожне натискання; брязкіт контактів ігнорується.
// Викликати кожні LOOP_PERIOD_MS.
static bool button_was_pressed(void)
{
    static bool pressed;                    // стан після захисту від брязкоту
    static int  unstable_ms;

    const bool raw = gpio_get_level(BUTTON_GPIO) == 0;
    unstable_ms = (raw == pressed) ? 0 : unstable_ms + LOOP_PERIOD_MS;
    if (unstable_ms < DEBOUNCE_MS) {
        return false;
    }
    unstable_ms = 0;
    pressed = raw;
    return pressed;
}

static void send_toggle(void)
{
    const char command = CMD_TOGGLE_LED;
    if (uart_write_bytes(LINK_UART, &command, 1) == 1) {
        ESP_LOGI(TAG, "кнопка натиснута -> надіслано '%c' на STM32", command);
    } else {
        ESP_LOGE(TAG, "не вдалося надіслати команду");
    }
}

static void handle_command(uint8_t command)
{
    static bool led_on;

    if (command == CMD_TOGGLE_LED) {
        led_on = !led_on;
        ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
        ESP_LOGI(TAG, "отримано '%c' від STM32 -> LED %s", command, led_on ? "увімкнено" : "вимкнено");
    } else {
        // Найчастіше це різна швидкість на платах або поганий контакт.
        ESP_LOGW(TAG, "невідомий байт 0x%02X", command);
    }
}

void app_main(void)
{
    gpio_setup();
    link_setup();
    ESP_LOGI(TAG, "UART1 готовий: %d бод, TX=GPIO%d, RX=GPIO%d", LINK_BAUD_RATE, LINK_TX_GPIO, LINK_RX_GPIO);

    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        if (button_was_pressed()) {
            send_toggle();
        }

        uint8_t command;
        while (uart_read_bytes(LINK_UART, &command, 1, 0) == 1) {   // 0 — не чекати
            handle_command(command);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(LOOP_PERIOD_MS));
    }
}
