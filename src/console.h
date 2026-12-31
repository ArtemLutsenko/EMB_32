#pragma once

// Як printf, але текст з'являється одразу, навіть без '\n' у кінці.
void console_print(const char *format, ...) __attribute__((format(printf, 1, 2)));
