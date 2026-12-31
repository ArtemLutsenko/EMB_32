// Спільні налаштування мініпроєкту: яка програма працює і куди що підключено.
#pragma once

// ---------------- Вибір програми ----------------
// Лишити один рядок без коментаря і прошити плату.
#define APP app_light_servo         // фоторезистор керує сервоприводом (рефакторинг)
// #define APP app_encoder_servo    // енкодер керує сервоприводом
// #define APP app_safe             // сейф із пін-кодом
// #define APP app_calculator       // калькулятор

// ---------------- Піни ----------------
#define ENCODER_CLK_GPIO    4
#define ENCODER_DT_GPIO     5
#define ENCODER_SW_GPIO     6
#define SERVO_GPIO          7
#define LIGHT_ADC_CHANNEL   ADC_CHANNEL_8   // GPIO9
#define BUZZER_GPIO         15
#define RELAY_GPIO          16              // реле або LED, лише для сейфа

// ---------------- Головний цикл ----------------
#define LOOP_PERIOD_MS      10
