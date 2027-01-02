#include "face.h"
#include <stdlib.h>
#include "oled.h"

#define CENTER_X 64

static void line(int x0, int y0, int x1, int y1)
{
    const int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    const int step_x = x0 < x1 ? 1 : -1, step_y = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    while (true) {
        oled_pixel(x0, y0, true);
        if (x0 == x1 && y0 == y1) {
            return;
        }
        const int doubled = 2 * error;
        if (doubled >= dy) {
            error += dy;
            x0 += step_x;
        }
        if (doubled <= dx) {
            error += dx;
            y0 += step_y;
        }
    }
}

static bool in_ellipse(int dx, int dy, int rx, int ry)
{
    return dx * dx * ry * ry + dy * dy * rx * rx <= rx * rx * ry * ry;
}

static void ellipse(int x, int y, int rx, int ry, bool on)
{
    for (int dy = -ry; dy <= ry; dy++) {
        for (int dx = -rx; dx <= rx; dx++) {
            if (in_ellipse(dx, dy, rx, ry)) {
                oled_pixel(x + dx, y + dy, on);
            }
        }
    }
}

// Половина мордочки: side = -1 ліва, 1 права.
static void half(int side, bool eyes_open)
{
    const int eye_x = CENTER_X + side * 13;

    if (eyes_open) {
        ellipse(eye_x, 33, 5, 6, true);
        ellipse(eye_x + 2, 31, 1, 2, false);        // відблиск
    } else {
        line(eye_x - 5, 34, eye_x + 5, 34);
        line(eye_x - 5, 35, eye_x + 5, 35);
    }
    for (int dx = -5; dx <= 5; dx++) {              // половина усмішки
        for (int dy = 0; dy <= 5; dy++) {
            if (in_ellipse(dx, dy, 5, 5) && !in_ellipse(dx, dy, 4, 4)) {
                oled_pixel(CENTER_X + side * 5 + dx, 48 + dy, true);
            }
        }
    }
    line(CENTER_X + side * 23, 44, CENTER_X + side * 50, 39);   // вуса
    line(CENTER_X + side * 23, 47, CENTER_X + side * 52, 47);
    line(CENTER_X + side * 23, 50, CENTER_X + side * 50, 55);
}

void face_draw(bool eyes_open)
{
    oled_clear();
    for (int side = -1; side <= 1; side += 2) {     // вуха
        for (int i = 0; i < 2; i++) {
            line(CENTER_X + side * (25 - i), 26, CENTER_X + side * (25 - i), 2);
            line(CENTER_X + side * 25, 2 + i, CENTER_X + side * 8, 16 + i);
        }
    }
    ellipse(CENTER_X, 39, 31, 24, true);            // голова: контур 2 пікселі
    ellipse(CENTER_X, 39, 29, 22, false);
    half(-1, eyes_open);
    half(1, eyes_open);
    for (int i = 0; i < 4; i++) {                   // ніс
        line(CENTER_X - 3 + i, 43 + i, CENTER_X + 3 - i, 43 + i);
    }
}
