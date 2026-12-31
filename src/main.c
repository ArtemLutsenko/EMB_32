// Модуль 3.7 — MiniProject: чотири програми на спільних модулях.
//
//   app_light_servo    фоторезистор -> серво (рефакторинг коду з уроку)
//   app_encoder_servo  енкодер -> серво
//   app_safe           сейф із пін-кодом
//   app_calculator     калькулятор
//
// Програма і піни вибираються в config.h.

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app.h"
#include "button.h"
#include "buzzer.h"
#include "config.h"
#include "console.h"
#include "encoder.h"

void app_main(void)
{
    const app_t *const app = &APP;

    encoder_init();
    button_init();
    buzzer_init();

    console_print("\n=== %s ===\n", app->name);
    app->start();

    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        const int steps = encoder_read_steps();
        if (steps != 0 && app->on_turn) {
            app->on_turn(steps);
        }

        const button_event_t event = button_poll();
        if (event != BUTTON_NONE && app->on_button) {
            app->on_button(event);
        }

        if (app->on_tick) {
            app->on_tick();
        }
        buzzer_tick();

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(LOOP_PERIOD_MS));
    }
}
