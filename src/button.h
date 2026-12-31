// Кнопка енкодера: захист від брязкоту, коротке і довге натискання.
#pragma once

typedef enum {
    BUTTON_NONE,
    BUTTON_CLICK,       // коротке натискання, подія на відпусканні
    BUTTON_LONG_PRESS,  // утримання, подія ще до відпускання
} button_event_t;

void button_init(void);

// Викликати кожні LOOP_PERIOD_MS.
button_event_t button_poll(void);
