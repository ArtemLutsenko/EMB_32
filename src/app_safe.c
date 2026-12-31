// Сейф із пін-кодом.
//
//   обертання в один бік   збільшує цифру: 0, 1 … 9, 0 …
//   зміна напрямку         підтверджує цифру; наступна починається з 0
//   після останньої цифри  зміна напрямку перевіряє код
//   натискання кнопки      скидає код; це теж витрачена спроба
//
// Три невдалі спроби — сирена і блокування до перезавантаження плати.
// Правильний код — мелодія, замок (серво) відкрито, реле ввімкнено.
// Натискання кнопки на відкритому сейфі знову його замикає.

#include <stddef.h>
#include <string.h>

#include "app.h"
#include "buzzer.h"
#include "console.h"
#include "relay.h"
#include "servo.h"

#define PIN_LENGTH          4
#define MAX_ATTEMPTS        3
#define LOCKED_DEG          0.0f
#define UNLOCKED_DEG        90.0f
#define SIREN_REPEATS       6           // приблизно 3 с

static const char SECRET_PIN[PIN_LENGTH + 1] = "2580";

static const note_t SUCCESS_MELODY[] = { {880, 150}, {REST, 50}, {1100, 150}, {REST, 50}, {1320, 300} };
static const note_t ERROR_MELODY[]   = { {400, 150}, {REST, 50}, {300, 250} };
static const note_t SIREN[]          = { {900, 250}, {600, 250} };

#define PLAY(melody, repeats) buzzer_play(melody, sizeof(melody) / sizeof((melody)[0]), repeats)

typedef enum {
    SAFE_ENTERING,
    SAFE_OPEN,
    SAFE_BLOCKED,
} safe_state_t;

static safe_state_t s_state;
static int  s_failed_attempts;
static char s_pin[PIN_LENGTH + 1];
static int  s_position;                 // яку цифру зараз набираємо
static int  s_direction;                // 0 — набір ще не почато

static void begin_attempt(void)
{
    s_state = SAFE_ENTERING;
    memset(s_pin, 0, sizeof(s_pin));
    s_position = 0;
    s_direction = 0;
    console_print("(поворот назад — підтвердити цифру, кнопка — скинути код)\n");
    console_print("Спроба %d/%d, код: ", s_failed_attempts + 1, MAX_ATTEMPTS);
}

static void lock(void)
{
    servo_write_deg(LOCKED_DEG);
    relay_set(false);
    s_failed_attempts = 0;
    console_print("Сейф замкнено.\n");
    begin_attempt();
}

static void unlock(void)
{
    s_state = SAFE_OPEN;
    servo_write_deg(UNLOCKED_DEG);
    relay_set(true);
    PLAY(SUCCESS_MELODY, 1);
    console_print("\nКод правильний, сейф відкрито. Натисни кнопку, щоб замкнути.\n");
}

static void fail_attempt(const char *reason)
{
    s_failed_attempts++;
    console_print("\n%s. Використано спроб: %d/%d\n", reason, s_failed_attempts, MAX_ATTEMPTS);

    if (s_failed_attempts >= MAX_ATTEMPTS) {
        s_state = SAFE_BLOCKED;
        PLAY(SIREN, SIREN_REPEATS);
        console_print("Сейф заблоковано до перезавантаження плати.\n");
        return;
    }
    PLAY(ERROR_MELODY, 1);
    begin_attempt();
}

static void start_digit(void)
{
    s_pin[s_position] = '0';
    console_print("0");
}

static void increment_digit(void)
{
    char *digit = &s_pin[s_position];
    *digit = (*digit == '9') ? '0' : *digit + 1;
    console_print("\b%c", *digit);      // '\b' повертає курсор, нова цифра лягає поверх старої
}

static void confirm_digit(void)
{
    s_position++;
    if (s_position < PIN_LENGTH) {
        start_digit();
    } else if (strcmp(s_pin, SECRET_PIN) == 0) {
        unlock();
    } else {
        fail_attempt("Неправильний код");
    }
}

static void turn_once(int direction)
{
    if (s_direction == 0) {             // перше клацання спроби
        s_direction = direction;
        start_digit();
    } else if (direction == s_direction) {
        increment_digit();
    } else {
        s_direction = direction;
        confirm_digit();                // може почати нову спробу і скинути напрямок
    }
}

static void start(void)
{
    relay_init();
    servo_init(LOCKED_DEG);
    begin_attempt();
}

static void on_turn(int steps)
{
    const int direction = steps > 0 ? 1 : -1;
    for (int left = steps * direction; left > 0 && s_state == SAFE_ENTERING; left--) {
        turn_once(direction);
    }
}

static void on_button(button_event_t event)
{
    (void)event;                        // коротке й довге натискання діють однаково
    if (s_state == SAFE_ENTERING) {
        fail_attempt("Код скинуто");
    } else if (s_state == SAFE_OPEN) {
        lock();
    }
}

const app_t app_safe = {
    .name      = "Сейф",
    .start     = start,
    .on_turn   = on_turn,
    .on_button = on_button,
};
