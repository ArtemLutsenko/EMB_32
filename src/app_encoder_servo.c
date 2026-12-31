// Енкодер керує сервоприводом.
//
//   клацання вправо/вліво  вал повертається на один крок
//   коротке натискання     крок 10° <-> 5°
//   довге утримання        вал у центр
//   спроба вийти за межі   короткий сигнал

#include <stdbool.h>
#include <stddef.h>

#include "app.h"
#include "buzzer.h"
#include "console.h"
#include "servo.h"

#define ANGLE_MIN_DEG       0
#define ANGLE_MAX_DEG       180
#define ANGLE_CENTER_DEG    90

#define STEP_COARSE_DEG     10
#define STEP_FINE_DEG       (STEP_COARSE_DEG / 2)

static const note_t LIMIT_BEEP[] = { {1000, 80} };

static int  s_angle_deg = ANGLE_CENTER_DEG;
static bool s_fine_step;

static int step_deg(void)
{
    return s_fine_step ? STEP_FINE_DEG : STEP_COARSE_DEG;
}

static int clamp_angle(int deg)
{
    if (deg < ANGLE_MIN_DEG) {
        return ANGLE_MIN_DEG;
    }
    return deg > ANGLE_MAX_DEG ? ANGLE_MAX_DEG : deg;
}

static void move_to(int deg)
{
    s_angle_deg = deg;
    servo_write_deg((float)deg);
    console_print("Кут: %3d° | крок: %d°\n", s_angle_deg, step_deg());
}

static void start(void)
{
    servo_init((float)s_angle_deg);
    console_print("Кут: %3d° | крок: %d°\n", s_angle_deg, step_deg());
}

static void on_turn(int steps)
{
    const int target = clamp_angle(s_angle_deg + steps * step_deg());

    if (target == s_angle_deg) {        // вал уже на межі, далі нікуди
        buzzer_play(LIMIT_BEEP, sizeof(LIMIT_BEEP) / sizeof(LIMIT_BEEP[0]), 1);
        console_print("Межа: %d°\n", s_angle_deg);
        return;
    }
    move_to(target);
}

static void on_button(button_event_t event)
{
    if (event == BUTTON_LONG_PRESS) {
        move_to(ANGLE_CENTER_DEG);
    } else {
        s_fine_step = !s_fine_step;
        console_print("Крок: %d°\n", step_deg());
    }
}

const app_t app_encoder_servo = {
    .name      = "Енкодер керує сервоприводом",
    .start     = start,
    .on_turn   = on_turn,
    .on_button = on_button,
};
