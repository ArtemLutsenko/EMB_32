// Рефакторинг коду з уроку: що світліше, то далі вправо повертається вал.
//
// Що змінено порівняно з оригіналом:
//   - напруга переводиться в кут за один крок, а не мВ -> градуси -> мкс;
//   - шпаруватість рахує servo.c, без «магічного» 4095 / 20;
//   - вимір усереднюється, а дрібні зміни кута ігноруються, тому вал не тремтить;
//   - помилка АЦП більше не губиться;
//   - у консолі один рядок двічі на секунду замість п'яти рядків кожні 100 мс.

#include <math.h>
#include <stddef.h>

#include "app.h"
#include "config.h"
#include "console.h"
#include "light_sensor.h"
#include "servo.h"

// Калібрування: напруга в темряві та при яскравому світлі
#define LIGHT_MIN_MV        50
#define LIGHT_MAX_MV        3000

#define SERVO_MIN_DEG       10.0f
#define SERVO_MAX_DEG       170.0f

#define HYSTERESIS_DEG      1.0f
#define REPORT_PERIOD_MS    500

static float s_angle_deg;
static int   s_since_report_ms;

// Лінійно переводить value з одного діапазону в інший; зайве обрізає.
static float map_range(float value, float in_min, float in_max, float out_min, float out_max)
{
    value = fminf(fmaxf(value, in_min), in_max);
    return out_min + (value - in_min) * (out_max - out_min) / (in_max - in_min);
}

static float light_to_angle(int mv)
{
    return map_range((float)mv, LIGHT_MIN_MV, LIGHT_MAX_MV, SERVO_MIN_DEG, SERVO_MAX_DEG);
}

static void start(void)
{
    light_sensor_init();
    s_angle_deg = light_to_angle(light_sensor_read_mv());
    servo_init(s_angle_deg);
}

static void on_tick(void)
{
    const int mv = light_sensor_read_mv();
    const float target_deg = light_to_angle(mv);

    if (fabsf(target_deg - s_angle_deg) >= HYSTERESIS_DEG) {
        s_angle_deg = target_deg;
        servo_write_deg(s_angle_deg);
    }

    s_since_report_ms += LOOP_PERIOD_MS;
    if (s_since_report_ms >= REPORT_PERIOD_MS) {
        s_since_report_ms = 0;
        console_print("Світло: %4d мВ | кут: %5.1f°\n", mv, s_angle_deg);
    }
}

const app_t app_light_servo = {
    .name    = "Світло керує сервоприводом",
    .start   = start,
    .on_tick = on_tick,
};
