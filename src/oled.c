#include "oled.h"
#include <stdint.h>
#include <string.h>

#define WIDTH      128
#define HEIGHT     64
#define TIMEOUT_MS 1000

#define CTRL_COMMANDS 0x00
#define CTRL_DATA     0x40

// Перший байт - керівний, далі 1024 байти зображення.
static uint8_t s_frame[1 + WIDTH * HEIGHT / 8] = { CTRL_DATA };

void oled_clear(void)
{
    memset(s_frame + 1, 0, sizeof(s_frame) - 1);
}

// Сторінка - 8 рядків, біт 0 вгорі.
void oled_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) {
        return;
    }
    uint8_t *byte = &s_frame[1 + x + (y / 8) * WIDTH];
    const uint8_t mask = 1 << (y % 8);
    *byte = on ? (*byte | mask) : (*byte & ~mask);
}

esp_err_t oled_show(i2c_master_dev_handle_t dev)
{
    static const uint8_t window[] = {
        CTRL_COMMANDS,
        0x21, 0x00, 0x7F,       // стовпці 0-127
        0x22, 0x00, 0x07,       // сторінки 0-7
    };
    esp_err_t err = i2c_master_transmit(dev, window, sizeof(window), TIMEOUT_MS);
    if (err == ESP_OK) {
        err = i2c_master_transmit(dev, s_frame, sizeof(s_frame), TIMEOUT_MS);
    }
    return err;
}

// Послідовність із плану домашки 4.2.
esp_err_t oled_init(i2c_master_dev_handle_t dev)
{
    static const uint8_t setup[] = {
        CTRL_COMMANDS,
        0xAE,                   // дисплей вимкнено
        0xD5, 0x80,             // частота генератора
        0xA8, 0x3F,             // 64 рядки
        0xD3, 0x00,             // без зміщення
        0x40,                   // початковий рядок 0
        0x20, 0x00,             // горизонтальна адресація
        0xA1, 0xC8,             // орієнтація
        0xDA, 0x12,             // виводи COM для 128x64
        0x81, 0x7F,             // контраст
        0xD9, 0xF1,             // pre-charge
        0xDB, 0x20,             // рівень VCOMH
        0xA4, 0xA6,             // показувати пам'ять, не інверсно
    };
    static const uint8_t on[] = { CTRL_COMMANDS, 0x8D, 0x14, 0xAF };

    esp_err_t err = i2c_master_transmit(dev, setup, sizeof(setup), TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    oled_clear();
    err = oled_show(dev);       // стерти сміття до ввімкнення
    if (err != ESP_OK) {
        return err;
    }
    return i2c_master_transmit(dev, on, sizeof(on), TIMEOUT_MS);
}
