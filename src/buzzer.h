// Неблокуючий плеєр для пасивного зумера (розвиток уроку 3.4).
#pragma once

#include <stddef.h>
#include <stdint.h>

#define REST 0                  // пауза замість ноти

typedef struct {
    uint16_t freq_hz;
    uint16_t duration_ms;
} note_t;

void buzzer_init(void);

// Починає мелодію з початку і одразу повертається. Масив нот має жити, поки вона грає.
void buzzer_play(const note_t *notes, size_t length, int repeats);

// Викликати кожні LOOP_PERIOD_MS.
void buzzer_tick(void);
