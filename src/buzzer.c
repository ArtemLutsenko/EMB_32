#include "buzzer.h"

#include "driver/ledc.h"
#include "esp_err.h"

#include "config.h"

// Таймер і канал не ті, що в сервоприводу: зміна висоти ноти не має чіпати його 50 Гц.
#define BUZZER_MODE     LEDC_LOW_SPEED_MODE
#define BUZZER_TIMER    LEDC_TIMER_1
#define BUZZER_CHANNEL  LEDC_CHANNEL_1
#define BUZZER_DUTY_ON  512             // 50 % від 2^10
#define BUZZER_START_HZ 1000

static struct {
    const note_t *notes;
    size_t        length;
    size_t        next;
    int           repeats_left;         // 0 — тиша
    int           note_left_ms;
} s_player;

void buzzer_init(void)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode      = BUZZER_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num       = BUZZER_TIMER,
        .freq_hz         = BUZZER_START_HZ,
        .clk_cfg         = LEDC_USE_XTAL_CLK,   // усі таймери LEDC мають одне джерело
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    const ledc_channel_config_t channel_cfg = {
        .gpio_num   = BUZZER_GPIO,
        .speed_mode = BUZZER_MODE,
        .channel    = BUZZER_CHANNEL,
        .timer_sel  = BUZZER_TIMER,
        .duty       = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_cfg));
}

static void set_tone(uint32_t freq_hz)
{
    if (freq_hz != REST) {
        ESP_ERROR_CHECK(ledc_set_freq(BUZZER_MODE, BUZZER_TIMER, freq_hz));
    }
    ESP_ERROR_CHECK(ledc_set_duty(BUZZER_MODE, BUZZER_CHANNEL, freq_hz == REST ? 0 : BUZZER_DUTY_ON));
    ESP_ERROR_CHECK(ledc_update_duty(BUZZER_MODE, BUZZER_CHANNEL));
}

void buzzer_play(const note_t *notes, size_t length, int repeats)
{
    s_player.notes = notes;
    s_player.length = length;
    s_player.next = 0;
    s_player.repeats_left = length > 0 ? repeats : 0;
    s_player.note_left_ms = 0;
}

void buzzer_tick(void)
{
    if (s_player.repeats_left == 0) {
        return;
    }

    s_player.note_left_ms -= LOOP_PERIOD_MS;
    if (s_player.note_left_ms > 0) {
        return;
    }

    if (s_player.next == s_player.length) {
        s_player.next = 0;
        if (--s_player.repeats_left == 0) {
            set_tone(REST);
            return;
        }
    }

    const note_t *note = &s_player.notes[s_player.next++];
    s_player.note_left_ms = note->duration_ms;
    set_tone(note->freq_hz);
}
