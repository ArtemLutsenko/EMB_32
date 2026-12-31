// Вихід на реле (або LED): дає доступ до обладнання, коли сейф відкрито.
#pragma once

#include <stdbool.h>

void relay_init(void);
void relay_set(bool on);
