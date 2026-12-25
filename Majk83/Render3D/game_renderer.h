#ifndef GAME_RENDERER_H
#define GAME_RENDERER_H

#include "gr_state.h"
#include "gr_platform.h"
#include "gr_sector.h"

typedef struct {
    int32_t sector_id;
    int32_t wall_idx;
} ExteriorWall;

static inline int gr_sector_visible_in_exterior_pass(
    const Map *map, int32_t sector_id, int32_t active_layer
) {
    if (!map || sector_id < 0 || sector_id >= map->sector_count) return 0;
    return (sector_id < MAX_TRACKED_SECTORS && sector_visited[sector_id]) ||
           map->sectors[sector_id].edit_layer == active_layer;
}

static void gr_prepare_patch_index(const Map *map) {
    free(gr_patch_offsets);
    free(gr_patch_indices);
    gr_patch_offsets = NULL;
    gr_patch_indices = NULL;
    if (!map || map->sector_count <= 0 || map->patch_count <= 0 || !map->patches) return;

    int32_t *offsets = (int32_t *)calloc((size_t)map->sector_count + 1, sizeof(int32_t));
    int32_t *indices = (int32_t *)malloc((size_t)map->patch_count * sizeof(int32_t));
    int32_t *cursor = (int32_t *)malloc((size_t)map->sector_count * sizeof(int32_t));
    if (!offsets || !indices || !cursor) {
        free(offsets);
        free(indices);
        free(cursor);
        return;
    }

    for (int32_t p = 0; p < map->patch_count; p++) {
        int32_t sec_id = map->patches[p].sector_id;
        if (sec_id >= 0 && sec_id < map->sector_count) offsets[sec_id + 1]++;
    }
    for (int32_t s = 1; s <= map->sector_count; s++) {
        offsets[s] += offsets[s - 1];
    }
    memcpy(cursor, offsets, (size_t)map->sector_count * sizeof(int32_t));
    for (int32_t p = 0; p < map->patch_count; p++) {
        int32_t sec_id = map->patches[p].sector_id;
        if (sec_id >= 0 && sec_id < map->sector_count) {
            indices[cursor[sec_id]++] = p;
        }
    }
    free(cursor);
    gr_patch_offsets = offsets;
    gr_patch_indices = indices;
}

static void gr_render_exterior_walls_band(
    const Map *map, const Player *player, const TextureAtlas *atlas,
    const ExteriorWall *walls, int32_t wall_count, int band_x0, int band_x1
) {
    if (!map || !player || !walls || band_x0 > band_x1) return;

    float cos_a = cosf(player->angle), sin_a = sinf(player->angle);
    float focal = (WIDTH * 0.5f) / FOV_SCALE;
    float half_w = WIDTH * 0.5f, half_h = (HEIGHT * 0.5f) + player->pitch;
    int center_x = WIDTH / 2, center_y = HEIGHT / 2;

    for (int32_t i = 0; i < wall_count; i++) {
        int32_t s = walls[i].sector_id;
        const Sector *sec = map->sectors + s;
        float sec_light = (sec->light_level > 0) ? ((float)sec->light_level / 255.0f) : 0.85f;
        int has_lights = lights_sector_has_any(s);

        int32_t w_idx = walls[i].wall_idx;
        const Wall *w = map->walls + w_idx;

        Vec2 v0 = map->vertices[w->v0];
        Vec2 v1 = map->vertices[w->v1];
        float full_dx = v1.x - v0.x, full_dy = v1.y - v0.y;
        float full_len = sqrtf(full_dx * full_dx + full_dy * full_dy);

        float dx0 = v0.x - player->x, dy0 = v0.y - player->y;
        float dx1 = v1.x - player->x, dy1 = v1.y - player->y;
        float tz0 = dx0 * cos_a + dy0 * sin_a, tx0 = -dx0 * sin_a + dy0 * cos_a;
        float tz1 = dx1 * cos_a + dy1 * sin_a, tx1 = -dx1 * sin_a + dy1 * cos_a;
        if (tz0 <= NEAR_Z && tz1 <= NEAR_Z) continue;

        float dir_x = (full_len > 1e-4f) ? (full_dx / full_len) : 1.0f;
            float dir_y = (full_len > 1e-4f) ? (full_dy / full_len) : 0.0f;
            float orig_u0 = v0.x * dir_x + v0.y * dir_y;
            float u0 = orig_u0, u1 = orig_u0 + full_len;
            float wx0 = v0.x, wy0 = v0.y, wx1 = v1.x, wy1 = v1.y;

            float fz0 = gr_eval_floor_z(map, s, v0.x, v0.y);
            float fz1 = gr_eval_floor_z(map, s, v1.x, v1.y);
            float cz0 = gr_eval_ceil_z(map, s, v0.x, v0.y);
            float cz1 = gr_eval_ceil_z(map, s, v1.x, v1.y);

            if (tz0 < NEAR_Z) {
                float t = (NEAR_Z - tz0) / (tz1 - tz0);
                tx0 += t * (tx1 - tx0); u0 += t * (u1 - u0);
                wx0 += t * (wx1 - wx0); wy0 += t * (wy1 - wy0);
                fz0 += t * (fz1 - fz0); cz0 += t * (cz1 - cz0);
                tz0 = NEAR_Z;
            }
            if (tz1 < NEAR_Z) {
                float t = (NEAR_Z - tz1) / (tz0 - tz1);
                tx1 += t * (tx0 - tx1); u1 += t * (u0 - u1);
                wx1 += t * (wx0 - wx1); wy1 += t * (wy0 - wy1);
                fz1 += t * (fz0 - fz1); cz1 += t * (cz0 - cz1);
                tz1 = NEAR_Z;
            }

            float sx0_f = half_w + (tx0 * focal) / tz0;
            float sx1_f = half_w + (tx1 * focal) / tz1;
            if (sx0_f >= sx1_f) continue;

            int x0 = (int)ceilf(sx0_f), x1 = (int)ceilf(sx1_f) - 1;
            if (x0 < band_x0) x0 = band_x0;
            if (x1 > band_x1) x1 = band_x1;
            if (x0 > x1) continue;

            float shade_angle = 0.75f + 0.25f * fabsf(full_dx / (full_len + 1e-4f));
            float uv_sx = (w->uv_scale_x != 0.0f) ? w->uv_scale_x : 1.0f;
            float uv_sy = (w->uv_scale_y != 0.0f) ? w->uv_scale_y : 1.0f;
            const Texture *mid_tex = textures_get(atlas, w->middle_tex);

            float inv_z0 = 1.0f / tz0, inv_z1 = 1.0f / tz1;
            float u_oz0 = u0 * inv_z0, u_oz1 = u1 * inv_z1;
            float wx_oz0 = wx0 * inv_z0, wx_oz1 = wx1 * inv_z1;
            float wy_oz0 = wy0 * inv_z0, wy_oz1 = wy1 * inv_z1;
            float ch_oz0 = (cz0 - player->eye_z) * inv_z0, ch_oz1 = (cz1 - player->eye_z) * inv_z1;
            float fh_oz0 = (fz0 - player->eye_z) * inv_z0, fh_oz1 = (fz1 - player->eye_z) * inv_z1;
            float span_x = (sx1_f - sx0_f > 1e-4f) ? (sx1_f - sx0_f) : 1e-4f;

        for (int x = x0; x <= x1; x++) {
                float t = ((float)x - sx0_f) / span_x;
                if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;

                float inv_z = inv_z0 + t * (inv_z1 - inv_z0);
                float z = 1.0f / inv_z;
                float ch_oz = ch_oz0 + t * (ch_oz1 - ch_oz0);
                float fh_oz = fh_oz0 + t * (fh_oz1 - fh_oz0);
                float y_ceil_f  = half_h - ch_oz * focal;
                float y_floor_f = half_h - fh_oz * focal;
                int dy0 = (int)ceilf(y_ceil_f);
                int dy1 = (int)ceilf(y_floor_f) - 1;
                if (dy0 < ceil_occlude_y[x]) dy0 = ceil_occlude_y[x];
                if (dy0 > dy1) continue;

                float world_u = (u_oz0 + t * (u_oz1 - u_oz0)) * z;
                float wall_u, v_top, v_bot;
                gr_compute_wall_uv(w, world_u, orig_u0, full_len,
                                   (ch_oz - fh_oz) * z, uv_sx, uv_sy,
                                   &wall_u, &v_top, &v_bot);

                float lr = sec_light, lg = sec_light, lb = sec_light;
                if (has_lights) {
                    float ar, ag, ab;
                    lights_eval_point(map, s,
                                      (wx_oz0 + t * (wx_oz1 - wx_oz0)) * z,
                                      (wy_oz0 + t * (wy_oz1 - wy_oz0)) * z, &ar, &ag, &ab);
                    lr += ar; lg += ag; lb += ab;
                }
                float base_mul = (1.0f / (1.0f + z * 0.08f)) * shade_angle;
                gr_draw_vline_z(x, dy0, dy1, y_ceil_f, y_floor_f, z, 1, wall_u, v_top, v_bot, mid_tex,
                                base_mul * lr, base_mul * lg, base_mul * lb);

                if (x == center_x && center_y >= dy0 && center_y <= dy1 &&
                    fabsf(zbuf[(HEIGHT / 2) * WIDTH + x] - z) < 1e-3f) {
                    gr_set_aim_target((AimTarget){AIM_HIT_MID_WALL, s, w_idx, -1, -1}, z);
                }
        }
    }
}

static void gr_render_exterior_platforms_band(
    const Map *map, const Player *player, const TextureAtlas *atlas,
    int32_t active_layer, int band_x0, int band_x1
) {
    if (!map || !player || map->platform_count <= 0 || band_x0 > band_x1) return;

    int full_top[WIDTH], full_bot[WIDTH];
    for (int x = band_x0; x <= band_x1; x++) {
        full_top[x] = ceil_occlude_y[x];
        full_bot[x] = HEIGHT - 1;
    }

    for (int32_t p = 0; p < map->platform_count; p++) {
        int32_t sec_id = map->platforms[p].sector_id;
        if (!gr_sector_visible_in_exterior_pass(map, sec_id, active_layer)) continue;

        const Sector *sec = map->sectors + sec_id;
        int is_tall_or_sky = ((sec->flags & SECTOR_FLAG_NO_CEILING) != 0) ||
                             (map->platforms[p].top_z > sec->ceiling_z + 0.01f);

        if (!is_tall_or_sky && sec_id < MAX_TRACKED_SECTORS && sector_visited[sec_id]) continue;

        float sec_light = (sec->light_level > 0) ? ((float)sec->light_level / 255.0f) : 0.85f;
        gr_render_platform(map, &map->platforms[p], p, player, atlas, sec_light, band_x0, band_x1, full_top, full_bot);
    }
}

static void gr_render_decals_band(
    const Map *map, const Player *player, const TextureAtlas *atlas,
    const SortItem *decals, int decal_count, int32_t active_layer, int band_x0, int band_x1
) {
    if (!map || !player || !atlas || decal_count <= 0 || band_x0 > band_x1) return;

    float cos_a = cosf(player->angle), sin_a = sinf(player->angle);
    float focal = (WIDTH * 0.5f) / FOV_SCALE;
    float half_w = WIDTH * 0.5f, half_h = (HEIGHT * 0.5f) + player->pitch;
    int center_x = WIDTH / 2, center_y = HEIGHT / 2;

    for (int d = 0; d < decal_count; d++) {
        int32_t ent_idx = decals[d].index;
        const Entity *e = &map->entities[ent_idx];
        if (!gr_sector_visible_in_exterior_pass(map, e->sector_id, active_layer)) continue;
        float dx = e->x - player->x, dy = e->y - player->y;
        float tz = dx * cos_a + dy * sin_a;
        float tx = -dx * sin_a + dy * cos_a;
        if (tz <= NEAR_Z) continue;

        float scale = (e->angle > 0.05f) ? e->angle : 1.0f;
        float half_size = 0.75f * scale;
        float center_z = e->z + half_size;

        float sx_center  = half_w + (tx * focal) / tz;
        float sy_top_f   = half_h - ((center_z + half_size - player->eye_z) * focal) / tz;
        float sy_bot_f   = half_h - ((center_z - half_size - player->eye_z) * focal) / tz;
        float spr_half_w = (half_size * focal) / tz;

        int x0 = (int)ceilf(sx_center - spr_half_w);
        int x1 = (int)ceilf(sx_center + spr_half_w) - 1;
        int y0 = (int)ceilf(sy_top_f);
        int y1 = (int)ceilf(sy_bot_f) - 1;
        if (x1 < band_x0 || x0 > band_x1 || y1 < 0 || y0 >= HEIGHT) continue;

        const Texture *tex = textures_get(atlas, e->tag);
        if (!tex || !tex->pixels) continue;

        float sec_light = (e->sector_id >= 0 && e->sector_id < map->sector_count && map->sectors[e->sector_id].light_level > 0)
                        ? ((float)map->sectors[e->sector_id].light_level / 255.0f) : 0.85f;
        float lr = sec_light, lg = sec_light, lb = sec_light;
        if (lights_sector_has_any(e->sector_id)) {
            float ar, ag, ab;
            lights_eval_point(map, e->sector_id, e->x, e->y, &ar, &ag, &ab);
            lr += ar; lg += ag; lb += ab;
        }
        float fog = 1.0f / (1.0f + tz * 0.08f);
        float sr = fog * lr, sg = fog * lg, sb = fog * lb;
        if (sr > 1.0f) sr = 1.0f;
        if (sg > 1.0f) sg = 1.0f;
        if (sb > 1.0f) sb = 1.0f;

        int cx0 = (x0 < band_x0) ? band_x0 : x0;
        int cx1 = (x1 > band_x1) ? band_x1 : x1;
        int cy0 = (y0 < 0) ? 0 : y0;
        int cy1 = (y1 >= HEIGHT) ? (HEIGHT - 1) : y1;
        float span_x = (2.0f * spr_half_w > 1e-4f) ? (2.0f * spr_half_w) : 1e-4f;
        float span_y = (sy_bot_f - sy_top_f > 1e-4f) ? (sy_bot_f - sy_top_f) : 1e-4f;

        for (int x = cx0; x <= cx1; x++) {
            float u = ((float)x - (sx_center - spr_half_w)) / span_x;
            int tx_i = ((int)floorf(u * (float)TEX_W)) & TEX_MASK;
            for (int y = cy0; y <= cy1; y++) {
                int idx = y * WIDTH + x;
                if (tz >= zbuf[idx] - 1e-4f) continue;

                float v = ((float)y - sy_top_f) / span_y;
                int ty_i = ((int)floorf(v * (float)TEX_H)) & TEX_MASK;
                uint32_t px = tex->pixels[(ty_i << tex->width_shift) + tx_i];
                uint8_t pr = (px >> 16) & 0xFF;
                uint8_t pg = (px >> 8) & 0xFF;
                uint8_t pb = px & 0xFF;

                // Transparent black (0x000000) or magenta (#FF00FF) background
                if ((px & 0x00FFFFFF) == 0 || (pr >= 230 && pg <= 30 && pb >= 230)) continue;

                zbuf[idx] = tz;
                framebuffer[idx].r = (uint8_t)(pr * sr);
                framebuffer[idx].g = (uint8_t)(pg * sg);
                framebuffer[idx].b = (uint8_t)(pb * sb);
                framebuffer[idx].a = 255;

                if (x == center_x && y == center_y) {
                    gr_set_aim_target((AimTarget){AIM_HIT_DECAL, e->sector_id, ent_idx, -1, -1}, tz);
                }
            }
        }
    }
}

static void render_3d_view(const Map *map, const Player *player, const TextureAtlas *atlas) {
    float anim_time = atlas ? atlas->anim_timer : 0.0f;
    float p_angle   = player ? player->angle : 0.0f;
    float p_pitch   = player ? player->pitch : 0.0f;
    gr_prepare_patch_index(map);

    // 1. Multi-core clear + skybox pass across all OpenMP threads
    #pragma omp parallel for schedule(static)
    for (int x = 0; x < WIDTH; x++) {
        y_top_clip[x] = 0;
        y_bot_clip[x] = HEIGHT - 1;
        ceil_occlude_y[x] = 0;
        col_z[x] = 1e30f;
        skybox_draw_column(x, 0, HEIGHT - 1, p_angle, p_pitch, anim_time);
        for (int y = 0; y < HEIGHT; y++) {
            zbuf[y * WIDTH + x] = 1e30f;
        }
    }

    memset(wall_in_stack, 0, sizeof(wall_in_stack));
    memset(sector_visited, 0, sizeof(sector_visited));
    g_aim_target = (AimTarget){AIM_HIT_NONE, -1, -1, -1, -1};
    g_aim_target_depth = 1e30f;

    float px = player ? player->x : 0.0f;
    float py = player ? player->y : 0.0f;
    float p_eye_z = player ? player->eye_z : PLAYER_EYE_HEIGHT;
    lights_prepare(map, anim_time, px, py);

    if (map && player && player->current_sector >= 0 && player->current_sector < map->sector_count) {
        // 2. Portal-clipped sector traversal
        int32_t start_sec = gr_find_camera_sector(map, px, py, p_eye_z, player->current_sector);
        int32_t active_layer = map->sectors[start_sec].edit_layer;
        gr_render_sector(map, player, atlas, anim_time, start_sec, -1, -1, 0, WIDTH - 1, 0);

        int32_t exterior_count = 0;
        for (int32_t s = 0; s < map->sector_count; s++) {
            if (!gr_sector_visible_in_exterior_pass(map, s, active_layer)) continue;
            const Sector *sec = &map->sectors[s];
            for (int32_t i = 0; i < sec->wall_count; i++) {
                if (map->walls[sec->first_wall + i].next_sector < 0) exterior_count++;
            }
        }
        ExteriorWall *exterior_walls = exterior_count
            ? (ExteriorWall *)malloc((size_t)exterior_count * sizeof(ExteriorWall)) : NULL;
        if (exterior_walls) {
            int32_t out = 0;
            for (int32_t s = 0; s < map->sector_count; s++) {
                if (!gr_sector_visible_in_exterior_pass(map, s, active_layer)) continue;
                const Sector *sec = &map->sectors[s];
                for (int32_t i = 0; i < sec->wall_count; i++) {
                    int32_t wall_idx = sec->first_wall + i;
                    if (map->walls[wall_idx].next_sector < 0) {
                        exterior_walls[out++] = (ExteriorWall){s, wall_idx};
                    }
                }
            }
        } else {
            exterior_count = 0;
        }

        // Gather and sort all decals; the depth buffer makes the draw order safe.
        int32_t decal_capacity = 0;
        for (int32_t i = 0; i < map->entity_count; i++) {
            if (map->entities[i].type_id == ENTITY_TYPE_DECAL) decal_capacity++;
        }
        SortItem *decals = decal_capacity
            ? (SortItem *)malloc((size_t)decal_capacity * sizeof(SortItem)) : NULL;
        int decal_count = 0;
        for (int32_t i = 0; decals && i < map->entity_count; i++) {
            if (map->entities[i].type_id == ENTITY_TYPE_DECAL) {
                float dx = map->entities[i].x - px;
                float dy = map->entities[i].y - py;
                decals[decal_count].index = i;
                decals[decal_count].sort_dist = dx * dx + dy * dy;
                decal_count++;
            }
        }
        if (decal_count > 1) {
            qsort(decals, (size_t)decal_count, sizeof(SortItem), gr_cmp_f2b);
        }

        // 3. Multi-core exterior walls, tall pillars/platforms, and decal sprites
        const int BAND_W = 64;
        #pragma omp parallel for schedule(dynamic, 1)
        for (int bx0 = 0; bx0 < WIDTH; bx0 += BAND_W) {
            int bx1 = bx0 + BAND_W - 1;
            if (bx1 >= WIDTH) bx1 = WIDTH - 1;
            gr_render_exterior_walls_band(map, player, atlas, exterior_walls, exterior_count, bx0, bx1);
            gr_render_exterior_platforms_band(map, player, atlas, active_layer, bx0, bx1);
            gr_render_decals_band(map, player, atlas, decals, decal_count, active_layer, bx0, bx1);
        }
        free(exterior_walls);
        free(decals);
    }

    free(gr_patch_offsets);
    free(gr_patch_indices);
    gr_patch_offsets = NULL;
    gr_patch_indices = NULL;

    int cx = WIDTH / 2, cy = HEIGHT / 2;
    for (int d = -5; d <= 5; d++) {
        draw_pixel(cx + d, cy, 255, 255, 255);
        draw_pixel(cx, cy + d, 255, 255, 255);
    }
}

#endif // GAME_RENDERER_H
