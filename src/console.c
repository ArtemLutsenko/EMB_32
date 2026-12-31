#include "console.h"

#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

void console_print(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    // Без цього рядок без '\n' застряг би в буферах, і зміни через '\b' не було б видно:
    fflush(stdout);             // буфер C-бібліотеки
    fsync(fileno(stdout));      // буфер USB-порту ESP32-S3
}
