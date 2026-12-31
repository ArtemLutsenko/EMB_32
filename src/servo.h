// Сервопривід SG90: PWM 50 Гц через LEDC (з уроку 3.5).
#pragma once

#define SERVO_TRAVEL_DEG    180.0f      // повний хід валу

// Вал одразу стає на start_deg, без зайвого ривка.
void servo_init(float start_deg);

// Кут від крайнього лівого положення; значення поза 0..SERVO_TRAVEL_DEG обрізаються.
void servo_write_deg(float deg);
