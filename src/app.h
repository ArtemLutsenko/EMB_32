// Програма — це набір реакцій на події. Події збирає main.c, тому програми
// не знають ні про піни, ні про драйвери, і жодна з них нічого не чекає.
#pragma once

#include "button.h"

typedef struct {
    const char *name;
    void (*start)(void);                    // один раз після запуску
    void (*on_turn)(int steps);             // енкодер: >0 — вправо, <0 — вліво; може бути NULL
    void (*on_button)(button_event_t event);// кнопка енкодера; може бути NULL
    void (*on_tick)(void);                  // кожні LOOP_PERIOD_MS; може бути NULL
} app_t;

extern const app_t app_light_servo;
extern const app_t app_encoder_servo;
extern const app_t app_safe;
extern const app_t app_calculator;
