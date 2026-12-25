#ifndef GAME_SKYBOX_H
#define GAME_SKYBOX_H

#include <stdint.h>
#include <math.h>
#include "config.h"
#include "types.h"
#include "draw2d.h"

#ifndef PI_F
#define PI_F 3.14159265358979323846f
#endif

static inline uint32_t sky_hash(uint32_t x, uint32_t y) {
    uint32_t h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline Pixel skybox_eval_pixel(float yaw_norm, float pitch_norm, float anim_time) {
    // Base deep midnight space gradient
    float horizon = 1.0f - fabsf(pitch_norm);
    if (horizon < 0.0f) horizon = 0.0f;
    float h_glow = horizon * horizon * horizon;

    float r = 4.0f + h_glow * 10.0f;
    float g = 5.0f + h_glow * 12.0f;
    float b = 12.0f + h_glow * 24.0f;

    // Barely visible diagonal galaxy band
    float band_coord = sinf(yaw_norm * 2.0f * PI_F + 0.7f) * 0.42f - pitch_norm;
    float band_dist = fabsf(band_coord);
    if (band_dist < 0.38f) {
        float core = 1.0f - (band_dist / 0.38f);
        core = core * core * (3.0f - 2.0f * core);

        // Subtle dust lane modulation
        float dust = 0.65f + 0.35f * sinf(yaw_norm * 18.0f * PI_F + pitch_norm * 9.0f);
        float nebula = core * dust;

        r += nebula * 16.0f;
        g += nebula * 13.0f;
        b += nebula * 26.0f;
    }

    // Procedural starfield grid (wrapped horizontally across 360 degrees)
    const float grid_w = 320.0f;
    const float grid_h = 160.0f;
    float u = (yaw_norm - floorf(yaw_norm)) * grid_w;
    float v = (pitch_norm + 1.0f) * 0.5f * grid_h;

    int cell_x = (int)floorf(u);
    int cell_y = (int)floorf(v);
    float fx = u - (float)cell_x;
    float fy = v - (float)cell_y;

    uint32_t h = sky_hash((uint32_t)(cell_x % 320), (uint32_t)cell_y);

    // ~7% of cells contain a star
    if ((h & 1023u) < 72u) {
        float sx = 0.25f + 0.5f * ((float)((h >> 10) & 255u) / 255.0f);
        float sy = 0.25f + 0.5f * ((float)((h >> 18) & 255u) / 255.0f);
        float dx = fx - sx;
        float dy = fy - sy;
        float d2 = dx * dx + dy * dy;

        if (d2 < 0.14f) {
            float falloff = 1.0f - (d2 / 0.14f);
            falloff *= falloff;

            float mag = 0.35f + 0.65f * ((float)((h >> 26) & 63u) / 63.0f);
            float twinkle = 0.82f + 0.18f * sinf(anim_time * 2.5f + (float)(h & 255u));
            float star_lum = falloff * mag * twinkle * 220.0f;

            // Slight star color tint (cool blue-white to warm pale gold)
            uint32_t tint = (h >> 6) & 3u;
            if (tint == 0) {
                r += star_lum * 0.85f;
                g += star_lum * 0.92f;
                b += star_lum * 1.05f;
            } else if (tint == 1) {
                r += star_lum * 1.05f;
                g += star_lum * 0.95f;
                b += star_lum * 0.80f;
            } else {
                r += star_lum;
                g += star_lum;
                b += star_lum;
            }
        }
    }

    if (r > 255.0f) r = 255.0f;
    if (g > 255.0f) g = 255.0f;
    if (b > 255.0f) b = 255.0f;

    Pixel out = { (uint8_t)b, (uint8_t)g, (uint8_t)r, 255 };
    return out;
}

static inline void skybox_draw_column(
    int x, int y_start, int y_end,
    float player_angle, float player_pitch, float anim_time
) {
    if (0 > x || x >= WIDTH || y_start > y_end) return;
    if (0 > y_start) y_start = 0;
    if (y_end >= HEIGHT) y_end = HEIGHT - 1;
    if (y_start > y_end) return;

    // Horizontal angle per column
    float cam_x = ((float)x - (WIDTH * 0.5f)) / ((WIDTH * 0.5f) / 0.85f);
    float ray_angle = player_angle + atanf(cam_x);
    float yaw_norm = ray_angle / (2.0f * PI_F);

    float half_h = (HEIGHT * 0.5f) + player_pitch;
    float inv_sky_scale = 1.0f / (float)HEIGHT;

    Pixel *fb_ptr = framebuffer + (y_start * WIDTH + x);
    for (int y = y_start; y_end >= y; y++) {
        float pitch_norm = (half_h - (float)y) * inv_sky_scale;
        if (pitch_norm > 1.0f) pitch_norm = 1.0f;
        if (pitch_norm < -1.0f) pitch_norm = -1.0f;

        *fb_ptr = skybox_eval_pixel(yaw_norm, pitch_norm, anim_time);
        fb_ptr += WIDTH;
    }
}

#endif // GAME_SKYBOX_H
