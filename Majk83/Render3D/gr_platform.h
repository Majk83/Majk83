#ifndef GR_PLATFORM_H
#define GR_PLATFORM_H

#include "gr_state.h"

static inline void gr_draw_platform_flat(
    const Map *map, int x, int y_start, int y_end, float abs_h_focal, float half_h,
    float px, float py, float rdx, float rdy, float uv_mul,
    const Texture *tex, float sec_light, int is_bottom,
    int32_t sec_id, int32_t plat_idx
) {
    if (x < 0 || x >= WIDTH || y_start > y_end || !tex || !tex->pixels) return;
    if (y_start < 0) y_start = 0;
    if (y_end >= HEIGHT) y_end = HEIGHT - 1;
    if (y_start > y_end) return;

    const uint32_t *tex_pixels = tex->pixels;
    int shift = tex->width_shift;
    int has_lights = lights_sector_has_any(sec_id);
    int idx = y_start * WIDTH + x;

    for (int y = y_start; y <= y_end; y++, idx += WIDTH) {
        float dy = is_bottom ? (half_h - (float)y) : ((float)y - half_h);
        float row_z = (dy > 0.5f) ? (abs_h_focal / dy) : 50.0f;
        if (row_z >= zbuf[idx] - 1e-4f) continue;

        zbuf[idx] = row_z;
        if (x == WIDTH / 2 && y == HEIGHT / 2) {
            gr_set_aim_target((AimTarget){
                is_bottom ? AIM_HIT_PLATFORM_BOTTOM : AIM_HIT_PLATFORM_TOP,
                sec_id, -1, plat_idx, -1
            }, row_z);
        }

        float wx = px + rdx * row_z;
        float wy = py + rdy * row_z;

        int tx = ((int)floorf(wx * uv_mul * (float)TEX_W)) & TEX_MASK;
        int ty = ((int)floorf(wy * uv_mul * (float)TEX_H)) & TEX_MASK;
        uint32_t pixel = tex_pixels[(ty << shift) + tx];

        float fog = 1.0f / (1.0f + row_z * 0.08f);
        float lr = sec_light, lg = sec_light, lb = sec_light;
        if (has_lights) {
            float ar, ag, ab;
            lights_eval_point(map, sec_id, wx, wy, &ar, &ag, &ab);
            lr += ar; lg += ag; lb += ab;
        }

        float sr = fog * lr, sg = fog * lg, sb = fog * lb;
        if (sr > 1.0f) sr = 1.0f;
        if (sg > 1.0f) sg = 1.0f;
        if (sb > 1.0f) sb = 1.0f;

        framebuffer[idx].r = (uint8_t)(((pixel >> 16) & 0xFF) * sr);
        framebuffer[idx].g = (uint8_t)(((pixel >> 8) & 0xFF) * sg);
        framebuffer[idx].b = (uint8_t)((pixel & 0xFF) * sb);
        framebuffer[idx].a = 255;
    }
}

static inline void gr_render_platform(
    const Map *map, const Platform *plat, int32_t plat_idx, const Player *player,
    const TextureAtlas *atlas, float sec_light, int win_x0, int win_x1,
    const int *sec_top, const int *sec_bot
) {
    if (plat->vert_count < 3 || win_x0 > win_x1) return;

    int f_top[WIDTH], f_bot[WIDTH], b_top[WIDTH], b_bot[WIDTH];
    float f_z[WIDTH];

    const float PLAT_NEAR_Z = 0.02f;
    int cam_inside = gr_point_in_poly(plat->verts, plat->vert_count, player->x, player->y);
    for (int x = win_x0; x <= win_x1; x++) {
        f_top[x] = cam_inside ? (sec_bot[x] + 1) : HEIGHT;
        f_bot[x] = cam_inside ? sec_top[x] : -1;
        f_z[x]   = cam_inside ? 0.01f : 1e30f;
        b_top[x] = HEIGHT;
        b_bot[x] = -1;
    }

    float cos_a = cosf(player->angle), sin_a = sinf(player->angle);
    float focal = (WIDTH * 0.5f) / FOV_SCALE;
    float half_w = WIDTH * 0.5f, half_h = (HEIGHT * 0.5f) + player->pitch;
    float top_h = plat->top_z - player->eye_z, bot_h = plat->bottom_z - player->eye_z;
    float wall_h = plat->top_z - plat->bottom_z;
    float plat_uv_mul = (plat->flags & PLAT_FLAG_BIG_TEX) ? 0.25f : 1.0f;

    const Texture *top_tex = textures_get(atlas, plat->top_tex);
    const Texture *bot_tex = textures_get(atlas, plat->bottom_tex);

    int min_vis_x = cam_inside ? win_x0 : WIDTH;
    int max_vis_x = cam_inside ? win_x1 : -1;
    int has_lights = lights_sector_has_any(plat->sector_id);

    for (int i = 0; i < plat->vert_count; i++) {
        const Texture *side_tex = textures_get(atlas, plat->side_tex[i]);
        Vec2 v0 = plat->verts[i], v1 = plat->verts[(i + 1) % plat->vert_count];
        float full_dx = v1.x - v0.x, full_dy = v1.y - v0.y;
        float full_len = sqrtf(full_dx * full_dx + full_dy * full_dy);

        float dx0 = v0.x - player->x, dy0 = v0.y - player->y;
        float dx1 = v1.x - player->x, dy1 = v1.y - player->y;
        float orig_tz0 = dx0 * cos_a + dy0 * sin_a, tx0 = -dx0 * sin_a + dy0 * cos_a;
        float orig_tz1 = dx1 * cos_a + dy1 * sin_a, tx1 = -dx1 * sin_a + dy1 * cos_a;
        if (orig_tz0 <= PLAT_NEAR_Z && orig_tz1 <= PLAT_NEAR_Z) continue;

        float tz0 = orig_tz0, tz1 = orig_tz1;
        int is_front = ((tx1 * tz0 - tx0 * tz1) > 0.0f);
        float dir_x = (full_len > 1e-4f) ? (full_dx / full_len) : 1.0f;
        float dir_y = (full_len > 1e-4f) ? (full_dy / full_len) : 0.0f;
        float u0 = v0.x * dir_x + v0.y * dir_y, u1 = u0 + full_len;
        float wx0 = v0.x, wy0 = v0.y, wx1 = v1.x, wy1 = v1.y;

        if (tz0 < PLAT_NEAR_Z) {
            float t = (PLAT_NEAR_Z - tz0) / (tz1 - tz0);
            tx0 += t * (tx1 - tx0); u0 += t * (u1 - u0);
            wx0 += t * (wx1 - wx0); wy0 += t * (wy1 - wy0);
            tz0 = PLAT_NEAR_Z;
        }
        if (tz1 < PLAT_NEAR_Z) {
            float t = (PLAT_NEAR_Z - tz1) / (tz0 - tz1);
            tx1 += t * (tx0 - tx1); u1 += t * (u0 - u1);
            wx1 += t * (wx0 - wx1); wy1 += t * (wy0 - wy1);
            tz1 = PLAT_NEAR_Z;
        }

        float sx0_f = half_w + (tx0 * focal) / tz0;
        float sx1_f = half_w + (tx1 * focal) / tz1;
        if (fabsf(sx1_f - sx0_f) < 0.001f) continue;

        if (!is_front) {
            float tmp;
            tmp = sx0_f; sx0_f = sx1_f; sx1_f = tmp;
            tmp = tz0;   tz0   = tz1;   tz1   = tmp;
            tmp = u0;    u0    = u1;    u1    = tmp;
            tmp = wx0;   wx0   = wx1;   wx1   = tmp;
            tmp = wy0;   wy0   = wy1;   wy1   = tmp;
        }

        int x0 = (int)ceilf(sx0_f), x1 = (int)ceilf(sx1_f) - 1;
        if (cam_inside && !is_front) {
            if (orig_tz1 < PLAT_NEAR_Z) x0 = win_x0;
            if (orig_tz0 < PLAT_NEAR_Z) x1 = win_x1;
        }
        if (x0 < win_x0) x0 = win_x0;
        if (x1 > win_x1) x1 = win_x1;
        if (x0 > x1) continue;

        if (x0 < min_vis_x) min_vis_x = x0;
        if (x1 > max_vis_x) max_vis_x = x1;

        float inv_z0 = 1.0f / tz0, inv_z1 = 1.0f / tz1;
        float u_oz0 = u0 * inv_z0, u_oz1 = u1 * inv_z1;
        float wx_oz0 = wx0 * inv_z0, wx_oz1 = wx1 * inv_z1;
        float wy_oz0 = wy0 * inv_z0, wy_oz1 = wy1 * inv_z1;
        float span_x = (sx1_f - sx0_f > 1e-4f) ? (sx1_f - sx0_f) : 1e-4f;
        float shade_ang = 0.78f + 0.22f * fabsf(full_dx / (full_len + 1e-4f));

        for (int x = x0; x <= x1; x++) {
            if (sec_top[x] > sec_bot[x]) continue;
            float t = ((float)x - sx0_f) / span_x;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;

            float inv_z = inv_z0 + t * (inv_z1 - inv_z0);
            float z = 1.0f / inv_z;
            float yt_f = half_h - (top_h * focal) * inv_z;
            float yb_f = half_h - (bot_h * focal) * inv_z;
            int yt = (int)ceilf(yt_f), yb = (int)ceilf(yb_f);

            if (is_front) {
                if (z >= col_z[x]) continue;
                f_top[x] = yt; f_bot[x] = yb; f_z[x] = z;

                int dy0_c = (yt > sec_top[x]) ? yt : sec_top[x];
                int dy1_c = (yb - 1 < sec_bot[x]) ? (yb - 1) : sec_bot[x];
                if (dy0_c <= dy1_c) {
                    float wu = ((u_oz0 + t * (u_oz1 - u_oz0)) * z) * plat_uv_mul;
                    float lr = sec_light, lg = sec_light, lb = sec_light;
                    if (has_lights) {
                        float ar, ag, ab;
                        lights_eval_point(map, plat->sector_id,
                                          (wx_oz0 + t * (wx_oz1 - wx_oz0)) * z,
                                          (wy_oz0 + t * (wy_oz1 - wy_oz0)) * z, &ar, &ag, &ab);
                        lr += ar; lg += ag; lb += ab;
                    }
                    float base = (1.0f / (1.0f + z * 0.08f)) * shade_ang;
                    gr_draw_vline_z(x, dy0_c, dy1_c, yt_f, yb_f, z, 1, wu, 0.0f, wall_h * plat_uv_mul, side_tex,
                                    base * lr, base * lg, base * lb);

                    if (x == WIDTH / 2 && HEIGHT / 2 >= dy0_c && HEIGHT / 2 <= dy1_c &&
                        fabsf(zbuf[(HEIGHT / 2) * WIDTH + x] - z) < 1e-3f) {
                        gr_set_aim_target(
                            (AimTarget){AIM_HIT_PLATFORM_SIDE, plat->sector_id, i, plat_idx, -1}, z);
                    }
                }
            } else {
                if (yt < b_top[x]) b_top[x] = yt;
                if (yb > b_bot[x]) b_bot[x] = yb;
            }
        }
    }

    for (int x = min_vis_x; x <= max_vis_x; x++) {
        if (sec_top[x] > sec_bot[x] || f_z[x] >= col_z[x]) continue;

        float cam_x = ((float)x - half_w) / focal;
        float rdx = cos_a - sin_a * cam_x;
        float rdy = sin_a + cos_a * cam_x;

        if (player->eye_z > plat->top_z && b_top[x] < f_top[x]) {
            int cy0 = (b_top[x] > sec_top[x]) ? b_top[x] : sec_top[x];
            int cy1 = (f_top[x] - 1 < sec_bot[x]) ? (f_top[x] - 1) : sec_bot[x];
            if (cy0 <= cy1) {
                gr_draw_platform_flat(map, x, cy0, cy1, fabsf(top_h) * focal, half_h,
                                      player->x, player->y, rdx, rdy, plat_uv_mul, top_tex, sec_light, 0,
                                      plat->sector_id, plat_idx);
            }
        } else if (player->eye_z < plat->bottom_z && f_bot[x] < b_bot[x]) {
            int cy0 = (f_bot[x] > sec_top[x]) ? f_bot[x] : sec_top[x];
            int cy1 = (b_bot[x] - 1 < sec_bot[x]) ? (b_bot[x] - 1) : sec_bot[x];
            if (cy0 <= cy1) {
                gr_draw_platform_flat(map, x, cy0, cy1, fabsf(bot_h) * focal, half_h,
                                      player->x, player->y, rdx, rdy, plat_uv_mul, bot_tex, sec_light, 1,
                                      plat->sector_id, plat_idx);
            }
        }
    }
}

#endif // GR_PLATFORM_H
