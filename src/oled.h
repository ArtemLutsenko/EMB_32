// OLED 128x64 на SSD1306, I2C.
#pragma once
#include <stdbool.h>
#include "driver/i2c_master.h"

esp_err_t oled_init(i2c_master_dev_handle_t dev);
void oled_clear(void);                              // очищає лише буфер
void oled_pixel(int x, int y, bool on);              // малює в буфер
esp_err_t oled_show(i2c_master_dev_handle_t dev);   // надсилає буфер на екран
