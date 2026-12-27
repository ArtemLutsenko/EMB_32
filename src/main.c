// Модуль 3.4 — Домашнє завдання 1: неблокуючий аудіо-плеєр для зумера
//
// esp_timer кожні 50 мс -> on_tick() -> player_tick() -> LEDC (PWM) -> пасивний зумер.
// Плеєр ніколи не чекає: за один тік він робить крихітний крок і одразу виходить.
// LED блимає з того самого тіку: якби плеєр блокував програму, LED би завмирав.
//
// Схема:
//   GPIO4 --- 220 Ом --- (+) пасивний зумер (-) --- GND
//   GPIO5 --- 220 Ом --- LED --- GND

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

// ---------------- Налаштування ----------------
#define BUZZER_GPIO         GPIO_NUM_4
#define LED_GPIO            GPIO_NUM_5

#define TICK_MS             50              // фіксований часовий тік
#define LED_TOGGLE_TICKS    5               // LED перемикається кожні 5 * 50 = 250 мс

#define BUZZER_MODE         LEDC_LOW_SPEED_MODE
#define BUZZER_TIMER        LEDC_TIMER_0
#define BUZZER_CHANNEL      LEDC_CHANNEL_0
#define BUZZER_DUTY_ON      512             // 50 % від 2^10 = 1024 — найгучніше
#define BUZZER_DUTY_OFF     0               // тиша

static const char *TAG = "HW_3_4";

// ---------------- Мелодія ----------------
#define REST      0                         // пауза
#define NOTE_C4   262
#define NOTE_D4   294
#define NOTE_E4   330
#define NOTE_F4   349
#define NOTE_G4   392

// Тривалості в тіках по 50 мс
#define EIGHTH          3                   // 150 мс
#define QUARTER         6                   // 300 мс
#define QUARTER_DOT     9                   // 450 мс (чверть із крапкою)
#define HALF            12                  // 600 мс
#define WHOLE           24                  // 1200 мс

typedef struct {
    uint16_t freq_hz;                       // REST = тиша
    uint16_t ticks;                         // тривалість у тіках по TICK_MS
} note_t;

// Jingle Bells, приспів. Один рядок = один такт (4 чверті).
static const note_t JINGLE_BELLS[] = {
    {NOTE_E4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, HALF},
    {NOTE_E4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, HALF},
    {NOTE_E4, QUARTER}, {NOTE_G4, QUARTER}, {NOTE_C4, QUARTER_DOT}, {NOTE_D4, EIGHTH},
    {NOTE_E4, WHOLE},

    {NOTE_F4, QUARTER}, {NOTE_F4, QUARTER}, {NOTE_F4, QUARTER_DOT}, {NOTE_F4, EIGHTH},
    {NOTE_F4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, EIGHTH}, {NOTE_E4, EIGHTH},
    {NOTE_E4, QUARTER}, {NOTE_D4, QUARTER}, {NOTE_D4, QUARTER}, {NOTE_E4, QUARTER},
    {NOTE_D4, HALF}, {NOTE_G4, HALF},

    {NOTE_E4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, HALF},
    {NOTE_E4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, HALF},
    {NOTE_E4, QUARTER}, {NOTE_G4, QUARTER}, {NOTE_C4, QUARTER_DOT}, {NOTE_D4, EIGHTH},
    {NOTE_E4, WHOLE},

    {NOTE_F4, QUARTER}, {NOTE_F4, QUARTER}, {NOTE_F4, QUARTER_DOT}, {NOTE_F4, EIGHTH},
    {NOTE_F4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, QUARTER}, {NOTE_E4, EIGHTH}, {NOTE_E4, EIGHTH},
    {NOTE_G4, QUARTER}, {NOTE_G4, QUARTER}, {NOTE_F4, QUARTER}, {NOTE_D4, QUARTER},
    {NOTE_C4, WHOLE},

    {REST, 40},                             // 2 с тиші перед повтором
};

// ---------------- Зумер (LEDC) ----------------
static void buzzer_init(void)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode      = BUZZER_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num       = BUZZER_TIMER,
        .freq_hz         = NOTE_C4,         // початкова, далі міняємо через ledc_set_freq
        .clk_cfg         = LEDC_USE_APB_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    const ledc_channel_config_t channel_cfg = {
        .gpio_num   = BUZZER_GPIO,
        .speed_mode = BUZZER_MODE,
        .channel    = BUZZER_CHANNEL,
        .timer_sel  = BUZZER_TIMER,
        .duty       = BUZZER_DUTY_OFF,      // стартуємо в тиші
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_cfg));
}

// Частота PWM = висота ноти, duty = є звук чи немає.
// Після виклику LEDC генерує сигнал апаратно, без участі процесора.
static void buzzer_tone(uint32_t freq_hz)
{
    if (freq_hz != REST) {
        ESP_ERROR_CHECK(ledc_set_freq(BUZZER_MODE, BUZZER_TIMER, freq_hz));
    }
    const uint32_t duty = (freq_hz == REST) ? BUZZER_DUTY_OFF : BUZZER_DUTY_ON;
    ESP_ERROR_CHECK(ledc_set_duty(BUZZER_MODE, BUZZER_CHANNEL, duty));
    ESP_ERROR_CHECK(ledc_update_duty(BUZZER_MODE, BUZZER_CHANNEL));
}

// ---------------- Плеєр ----------------
// Замість delay() плеєр пам'ятає, де зупинився: яка нота і скільки тіків їй лишилось.
typedef struct {
    const note_t *notes;
    size_t        length;
    size_t        index;                    // наступна нота
    uint16_t      ticks_left;               // скільки тіків ще триває поточна нота
    bool          loop;
    bool          playing;
} player_t;

static player_t s_player;

static void player_start(const note_t *notes, size_t length, bool loop)
{
    s_player = (player_t){
        .notes   = notes,
        .length  = length,
        .loop    = loop,
        .playing = length > 0,
    };
}

// Викликається раз на TICK_MS. Жодних очікувань усередині.
static void player_tick(void)
{
    player_t *p = &s_player;

    if (!p->playing) {
        return;
    }

    if (p->ticks_left == 0) {               // попередня нота закінчилась
        if (p->index == p->length) {        // ...і вона була останньою
            if (!p->loop) {
                p->playing = false;
                buzzer_tone(REST);
                ESP_LOGI(TAG, "Мелодію завершено");
                return;
            }
            p->index = 0;
        }
        const note_t *note = &p->notes[p->index++];
        p->ticks_left = note->ticks;
        buzzer_tone(note->freq_hz);
        ESP_LOGI(TAG, "нота %2u/%u: %3u Гц, %u мс", (unsigned)p->index, (unsigned)p->length,
                 (unsigned)note->freq_hz, (unsigned)(note->ticks * TICK_MS));
    } else if (p->ticks_left == 1) {
        buzzer_tone(REST);                  // останній тік ноти мовчить, щоб E E не злились
    }

    p->ticks_left--;
}

// ---------------- LED: "решта програми" ----------------
static void led_init(void)
{
    const gpio_config_t led_conf = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_conf));
    gpio_set_level(LED_GPIO, 0);
}

static void led_tick(void)
{
    static uint32_t ticks;
    static bool on;

    if (++ticks >= LED_TOGGLE_TICKS) {
        ticks = 0;
        on = !on;
        gpio_set_level(LED_GPIO, on);
    }
}

// ---------------- Тік ----------------
static void on_tick(void *arg)
{
    (void)arg;
    player_tick();
    led_tick();
}

// ---------------- main ----------------
void app_main(void)
{
    led_init();
    buzzer_init();
    player_start(JINGLE_BELLS, sizeof(JINGLE_BELLS) / sizeof(JINGLE_BELLS[0]), true);

    const esp_timer_create_args_t tick_args = {
        .callback = on_tick,
        .name     = "tick",
    };
    esp_timer_handle_t tick_timer = NULL;
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(tick_timer, TICK_MS * 1000));   // період у мкс

    // app_main тут завершується, а мелодія і LED працюють далі від таймера.
    ESP_LOGI(TAG, "app_main завершено, зумер: GPIO%d, LED: GPIO%d, тік: %d мс",
             BUZZER_GPIO, LED_GPIO, TICK_MS);
}
