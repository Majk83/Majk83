#ifndef CORE_DRAW2D_H
#define CORE_DRAW2D_H

#include <stdint.h>
#include <stdlib.h>

#include "config.h"
#include "types.h"

static Pixel framebuffer[WIDTH * HEIGHT];

static inline void draw_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if ((unsigned)x < WIDTH && (unsigned)y < HEIGHT) {
        int index = y * WIDTH + x;
        framebuffer[index].r = r;
        framebuffer[index].g = g;
        framebuffer[index].b = b;
        framebuffer[index].a = 255;
    }
}

static void draw_line(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    while (1) {
        draw_pixel(x0, y0, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

static void draw_rectangle(int x, int y, int width, int height, uint8_t r, uint8_t g, uint8_t b) {
    int x1 = x + width - 1;
    int y1 = y + height - 1;
    draw_line(x, y, x1, y, r, g, b);
    draw_line(x1, y, x1, y1, r, g, b);
    draw_line(x1, y1, x, y1, r, g, b);
    draw_line(x, y1, x, y, r, g, b);
}

static void draw_circle(int cx, int cy, int radius, uint8_t r, uint8_t g, uint8_t b) {
    if (radius <= 0) return;

    int x = radius;
    int y = 0;
    int err = 1 - x;

    while (x >= y) {
        draw_pixel(cx + x, cy + y, r, g, b);
        draw_pixel(cx + y, cy + x, r, g, b);
        draw_pixel(cx - y, cy + x, r, g, b);
        draw_pixel(cx - x, cy + y, r, g, b);
        draw_pixel(cx - x, cy - y, r, g, b);
        draw_pixel(cx - y, cy - x, r, g, b);
        draw_pixel(cx + y, cy - x, r, g, b);
        draw_pixel(cx + x, cy - y, r, g, b);

        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

#endif // CORE_DRAW2D_H
