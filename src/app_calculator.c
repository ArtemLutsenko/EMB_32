// Калькулятор: обертання змінює поточне поле, натискання підтверджує його.
//
//   234  ->  234 +  ->  234 + 77  ->  234 + 77 = 311
//
// Повільне обертання змінює число на 1, швидке — на 10, дуже швидке — на 100.

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "config.h"
#include "console.h"

#define OPERAND_LIMIT       9999        // добуток гарантовано вміщується в int
#define FAST_STEP_MS        50          // пауза між клацаннями, коротша за цю, — швидко
#define VERY_FAST_STEP_MS   20
#define IDLE_MAX_MS         1000        // довшу паузу рахувати немає сенсу

typedef enum {
    FIELD_LEFT,
    FIELD_OPERATION,
    FIELD_RIGHT,
} field_t;

static const char OPERATIONS[] = { '+', '-', '*', '/' };
#define OPERATION_COUNT ((int)sizeof(OPERATIONS))

static field_t s_field;
static int  s_left;
static int  s_right;
static int  s_operation;                // індекс в OPERATIONS
static int  s_shown_length;             // скільки символів поточного поля вже на екрані
static int  s_idle_ms = IDLE_MAX_MS;    // час від останнього клацання
static int  s_last_direction;

// Замінює поле на екрані: '\b' стирає старе значення, далі друкується нове.
static void show_field(void)
{
    char text[16];
    if (s_field == FIELD_OPERATION) {
        snprintf(text, sizeof(text), "%c", OPERATIONS[s_operation]);
    } else {
        snprintf(text, sizeof(text), "%d", s_field == FIELD_LEFT ? s_left : s_right);
    }

    for (int i = 0; i < s_shown_length; i++) {
        console_print("\b \b");
    }
    console_print("%s", text);
    s_shown_length = (int)strlen(text);
}

static void open_field(field_t field)
{
    s_field = field;
    s_shown_length = 0;                 // попередні поля більше не чіпаємо
    s_last_direction = 0;               // нове поле починаємо з повільного кроку
    show_field();
}

static void begin_expression(void)
{
    s_left = 0;
    s_right = 0;
    s_operation = 0;
    open_field(FIELD_LEFT);
}

static void print_result(void)
{
    switch (OPERATIONS[s_operation]) {
    case '+':
        console_print(" = %d\n", s_left + s_right);
        break;
    case '-':
        console_print(" = %d\n", s_left - s_right);
        break;
    case '*':
        console_print(" = %d\n", s_left * s_right);
        break;
    case '/':
        if (s_right == 0) {
            console_print(" = помилка: ділення на нуль\n");
        } else if (s_left % s_right == 0) {
            console_print(" = %d\n", s_left / s_right);
        } else {
            console_print(" = %.6g\n", (double)s_left / s_right);
        }
        break;
    }
}

// Прискорення діє лише в одному напрямку: після розвороту крок знову 1,
// тому число, яке проскочило, легко виправити.
static int step_size(int steps)
{
    const int direction = steps > 0 ? 1 : -1;
    const int ms_per_step = s_idle_ms / (steps * direction);
    const bool same_direction = direction == s_last_direction;

    s_last_direction = direction;
    s_idle_ms = 0;

    if (!same_direction || ms_per_step > FAST_STEP_MS) {
        return 1;
    }
    return ms_per_step > VERY_FAST_STEP_MS ? 10 : 100;
}

static int change_operand(int value, int steps)
{
    value += steps * step_size(steps);
    if (value > OPERAND_LIMIT) {
        return OPERAND_LIMIT;
    }
    return value < -OPERAND_LIMIT ? -OPERAND_LIMIT : value;
}

static void on_turn(int steps)
{
    switch (s_field) {
    case FIELD_LEFT:
        s_left = change_operand(s_left, steps);
        break;
    case FIELD_OPERATION:
        s_operation = ((s_operation + steps) % OPERATION_COUNT + OPERATION_COUNT) % OPERATION_COUNT;
        break;
    case FIELD_RIGHT:
        s_right = change_operand(s_right, steps);
        break;
    }
    show_field();
}

static void on_button(button_event_t event)
{
    (void)event;                        // коротке й довге натискання діють однаково
    switch (s_field) {
    case FIELD_LEFT:
        console_print(" ");
        open_field(FIELD_OPERATION);
        break;
    case FIELD_OPERATION:
        console_print(" ");
        open_field(FIELD_RIGHT);
        break;
    case FIELD_RIGHT:
        print_result();
        begin_expression();
        break;
    }
}

static void on_tick(void)
{
    if (s_idle_ms < IDLE_MAX_MS) {
        s_idle_ms += LOOP_PERIOD_MS;
    }
}

const app_t app_calculator = {
    .name      = "Калькулятор",
    .start     = begin_expression,
    .on_turn   = on_turn,
    .on_button = on_button,
    .on_tick   = on_tick,
};
