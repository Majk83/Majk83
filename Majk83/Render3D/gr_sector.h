#ifndef GR_SECTOR_H
#define GR_SECTOR_H

#include "gr_state.h"
#include "gr_platform.h"

static inline void gr_render_sector(
    const Map *map, const Player *player, const TextureAtlas *atlas,
    float anim_time, int32_t sec_id, int32_t come_from_sector, int32_t come_from_wall,
    int win_x0, int win_x1, int depth
) {
    (void)come_from_sector;
    if (sec_id < 0 || sec_id >= map->sector_count || depth >= MAX_PORTAL_DEPTH || win_x0 > win_x1) return;
    if (sec_id < MAX_TRACKED_SECTORS) sector_visited[sec_id] = 1;
    if (depth == 0) {
        for (int x = win_x0; x <= win_x1; x++) entry_z[x] = 0.0f;
    }

    const Sector *sec = map->sectors + sec_id;
    float sec_light = (sec->light_level > 0) ? ((float)sec->light_level / 255.0f) : 0.85f;
    int sec_no_ceil = (sec->flags & SECTOR_FLAG_NO_CEILING) != 0;

    int sec_top[WIDTH], sec_bot[WIDTH];
    for (int x = win_x0; x <= win_x1; x++) {
        sec_top[x] = sec_no_ceil ? ceil_occlude_y[x] : y_top_clip[x];
        sec_bot[x] = y_bot_clip[x];
    }

    const Texture *floor_tex = textures_get(atlas, sec->floor_tex);
    const Texture *ceil_tex  = (!sec_no_ceil && sec->ceiling_tex >= 0) ? textures_get(atlas, sec->ceiling_tex) : NULL;

    float cos_a = cosf(player->angle), sin_a = sinf(player->angle);
    float focal = (WIDTH * 0.5f) / FOV_SCALE;
    float half_w = WIDTH * 0.5f, half_h = (HEIGHT * 0.5f) + player->pitch;

    float floor_angle = sec->floor_tex_angle + sec->floor_spin_speed * anim_time;
    float ceil_angle  = sec->ceiling_tex_angle + sec->ceiling_spin_speed * anim_time;
    float floor_cos = cosf(floor_angle), floor_sin = sinf(floor_angle);
    float ceil_cos  = cosf(ceil_angle),  ceil_sin  = sinf(ceil_angle);
    float floor_scroll_x = sec->floor_scroll_x * anim_time;
    float floor_scroll_y = sec->floor_scroll_y * anim_time;
    float ceil_scroll_x  = sec->ceiling_scroll_x * anim_time;
    float ceil_scroll_y  = sec->ceiling_scroll_y * anim_time;

    int32_t count = sec->wall_count;
    SortItem local_sorted[MAX_SECTOR_WALLS];
    SortItem *sorted = local_sorted;
    if (count > MAX_SECTOR_WALLS) {
        sorted = (SortItem *)malloc((size_t)count * sizeof(SortItem));
        if (!sorted) return;
    }

    for (int32_t i = 0; i < count; i++) {
        int32_t w_idx = sec->first_wall + i;
        const Wall *w = map->walls + w_idx;
        Vec2 a = map->vertices[w->v0], b = map->vertices[w->v1];
        float abx = b.x - a.x, aby = b.y - a.y, len_sq = abx * abx + aby * aby;
        float t = (len_sq > 1e-4f) ? (((player->x - a.x) * abx + (player->y - a.y) * aby) / len_sq) : 0.0f;
        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
        float dx = (a.x + t * abx) - player->x, dy = (a.y + t * aby) - player->y;
        sorted[i].index = w_idx;
        sorted[i].sort_dist = dx * dx + dy * dy;
    }
    qsort(sorted, (size_t)count, sizeof(SortItem), gr_cmp_f2b);

    int center_x = WIDTH / 2, center_y = HEIGHT / 2;
    int has_lights = (g_lights.count > 0);
    uint8_t portal_col_open[WIDTH];
    float portal_col_z[WIDTH];

    for (int32_t i = 0; i < count; i++) {
        int32_t cur_wall_idx = sorted[i].index;
        if (cur_wall_idx == come_from_wall) continue;
        if (cur_wall_idx < MAX_STACK_WALLS && wall_in_stack[cur_wall_idx]) continue;

        const Wall *w = map->walls + cur_wall_idx;

        int is_portal = (w->next_sector >= 0 && w->next_sector < map->sector_count);
        const Sector *next_sec = is_portal ? (map->sectors + w->next_sector) : NULL;
        float wall_near_z = is_portal ? 0.002f : NEAR_Z;

        Vec2 v0 = map->vertices[w->v1], v1 = map->vertices[w->v0];
        float full_dx = v1.x - v0.x, full_dy = v1.y - v0.y;
        float full_len = sqrtf(full_dx * full_dx + full_dy * full_dy);

        float dx0 = v0.x - player->x, dy0 = v0.y - player->y;
        float dx1 = v1.x - player->x, dy1 = v1.y - player->y;
        float orig_tz0 = dx0 * cos_a + dy0 * sin_a, orig_tx0 = -dx0 * sin_a + dy0 * cos_a;
        float orig_tz1 = dx1 * cos_a + dy1 * sin_a, orig_tx1 = -dx1 * sin_a + dy1 * cos_a;
        if (orig_tz0 <= wall_near_z && orig_tz1 <= wall_near_z) continue;

        float dir_x = (full_len > 1e-4f) ? (full_dx / full_len) : 1.0f;
        float dir_y = (full_len > 1e-4f) ? (full_dy / full_len) : 0.0f;
        float orig_u0 = v0.x * dir_x + v0.y * dir_y, orig_u1 = orig_u0 + full_len;

        float fz0 = gr_eval_floor_z(map, sec_id, v0.x, v0.y);
        float fz1 = gr_eval_floor_z(map, sec_id, v1.x, v1.y);
        float cz0 = gr_eval_ceil_z(map, sec_id, v0.x, v0.y);
        float cz1 = gr_eval_ceil_z(map, sec_id, v1.x, v1.y);

        float nfz0 = is_portal ? gr_eval_floor_z(map, w->next_sector, v0.x, v0.y) : 0.0f;
        float nfz1 = is_portal ? gr_eval_floor_z(map, w->next_sector, v1.x, v1.y) : 0.0f;
        float ncz0 = is_portal ? gr_eval_ceil_z(map, w->next_sector, v0.x, v0.y) : 0.0f;
        float ncz1 = is_portal ? gr_eval_ceil_z(map, w->next_sector, v1.x, v1.y) : 0.0f;

        float wx0 = v0.x, wy0 = v0.y, wx1 = v1.x, wy1 = v1.y;
        float tz0 = orig_tz0, tx0 = orig_tx0, u0 = orig_u0;
        float tz1 = orig_tz1, tx1 = orig_tx1, u1 = orig_u1;

        if (orig_tz0 < wall_near_z) {
            float t = (wall_near_z - orig_tz0) / (orig_tz1 - orig_tz0);
            tx0 += t * (orig_tx1 - orig_tx0); u0 += t * (orig_u1 - orig_u0);
            wx0 += t * (v1.x - v0.x);         wy0 += t * (v1.y - v0.y);
            fz0 += t * (fz1 - fz0);           cz0 += t * (cz1 - cz0);
            nfz0 += t * (nfz1 - nfz0);        ncz0 += t * (ncz1 - ncz0);
            tz0 = wall_near_z;
        }
        if (orig_tz1 < wall_near_z) {
            float t = (wall_near_z - orig_tz1) / (orig_tz0 - orig_tz1);
            tx1 += t * (orig_tx0 - orig_tx1); u1 += t * (orig_u0 - orig_u1);
            wx1 += t * (v0.x - v1.x);         wy1 += t * (v0.y - v1.y);
            fz1 += t * (fz0 - fz1);           cz1 += t * (cz0 - cz1);
            nfz1 += t * (nfz0 - nfz1);        ncz1 += t * (ncz0 - ncz1);
            tz1 = wall_near_z;
        }

        float sx0_f = half_w + (tx0 * focal) / tz0;
        float sx1_f = half_w + (tx1 * focal) / tz1;
        if (sx0_f >= sx1_f) continue;

        int x0 = (int)ceilf(sx0_f), x1 = (int)ceilf(sx1_f) - 1;
        if (is_portal) {
            if (orig_tz0 < wall_near_z) x0 = win_x0;
            if (orig_tz1 < wall_near_z) x1 = win_x1;
        }
        if (x0 < win_x0) x0 = win_x0;
        if (x1 > win_x1) x1 = win_x1;
        if (x0 > x1) continue;

        float shade_angle = 0.75f + 0.25f * fabsf(full_dx / (full_len + 1e-4f));
        float uv_sx = (w->uv_scale_x != 0.0f) ? w->uv_scale_x : 1.0f;
        float uv_sy = (w->uv_scale_y != 0.0f) ? w->uv_scale_y : 1.0f;

        const Texture *mid_tex   = textures_get(atlas, w->middle_tex);
        const Texture *upper_tex = textures_get(atlas, w->upper_tex);
        const Texture *lower_tex = textures_get(atlas, w->lower_tex);

        int portal_x0 = WIDTH, portal_x1 = -1;
        if (is_portal) memset(portal_col_open + x0, 0, (size_t)(x1 - x0 + 1));

        float inv_z0 = 1.0f / tz0, inv_z1 = 1.0f / tz1;
        float u_oz0 = u0 * inv_z0, u_oz1 = u1 * inv_z1;
        float wx_oz0 = wx0 * inv_z0, wx_oz1 = wx1 * inv_z1;
        float wy_oz0 = wy0 * inv_z0, wy_oz1 = wy1 * inv_z1;

        float ch_oz0 = (cz0 - player->eye_z) * inv_z0, ch_oz1 = (cz1 - player->eye_z) * inv_z1;
        float fh_oz0 = (fz0 - player->eye_z) * inv_z0, fh_oz1 = (fz1 - player->eye_z) * inv_z1;
        float nch_oz0 = (ncz0 - player->eye_z) * inv_z0, nch_oz1 = (ncz1 - player->eye_z) * inv_z1;
        float nfh_oz0 = (nfz0 - player->eye_z) * inv_z0, nfh_oz1 = (nfz1 - player->eye_z) * inv_z1;

        float span_x = (sx1_f - sx0_f > 1e-4f) ? (sx1_f - sx0_f) : 1e-4f;

        for (int x = x0; x <= x1; x++) {
            if (y_top_clip[x] > y_bot_clip[x]) continue;

            float t = ((float)x - sx0_f) / span_x;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;

            float inv_z = inv_z0 + t * (inv_z1 - inv_z0);
            float z = 1.0f / inv_z;
            if (z >= col_z[x] || z < entry_z[x] - 1e-3f) continue;

            float world_u = (u_oz0 + t * (u_oz1 - u_oz0)) * z;
            float lr = sec_light, lg = sec_light, lb = sec_light;
            if (has_lights) {
                float add_r, add_g, add_b;
                lights_eval_point(map, sec_id,
                                  (wx_oz0 + t * (wx_oz1 - wx_oz0)) * z,
                                  (wy_oz0 + t * (wy_oz1 - wy_oz0)) * z, &add_r, &add_g, &add_b);
                lr += add_r; lg += add_g; lb += add_b;
            }

            float base_mul = (1.0f / (1.0f + z * 0.08f)) * shade_angle;
            float sr = base_mul * lr, sg = base_mul * lg, sb = base_mul * lb;

            float ch_oz = ch_oz0 + t * (ch_oz1 - ch_oz0);
            float fh_oz = fh_oz0 + t * (fh_oz1 - fh_oz0);
            float y_ceil_f  = half_h - ch_oz * focal;
            float y_floor_f = half_h - fh_oz * focal;
            int y_ceil  = (int)ceilf(y_ceil_f);
            int y_floor = (int)ceilf(y_floor_f);

            float cur_ceil_z  = player->eye_z + ch_oz * z;
            float cur_floor_z = player->eye_z + fh_oz * z;

            float cam_x = ((float)x - half_w) / focal;
            float rdx = cos_a - sin_a * cam_x;
            float rdy = sin_a + cos_a * cam_x;

            if (y_ceil - 1 >= y_top_clip[x]) {
                int c_end = (y_ceil - 1 < y_bot_clip[x]) ? (y_ceil - 1) : y_bot_clip[x];
                int32_t hit_patch = -1;
                gr_draw_flat_column(map, atlas, sec_id, x, y_top_clip[x], c_end, focal, half_h,
                                    player->x, player->y, player->eye_z, player->angle, player->pitch, anim_time,
                                    rdx, rdy, ceil_cos, ceil_sin, ceil_scroll_x, ceil_scroll_y, ceil_tex, sec_light, 1,
                                    entry_z[x], &hit_patch);
                if (!sec_no_ceil && c_end + 1 > ceil_occlude_y[x]) {
                    ceil_occlude_y[x] = c_end + 1;
                }
                if (!sec_no_ceil && x == center_x && center_y >= y_top_clip[x] && center_y <= c_end) {
                    gr_set_aim_target((AimTarget){AIM_HIT_CEILING, sec_id, -1, -1, hit_patch}, z);
                }
            }

            if (y_bot_clip[x] >= y_floor) {
                int f_start = (y_floor > y_top_clip[x]) ? y_floor : y_top_clip[x];
                int32_t hit_patch = -1;
                gr_draw_flat_column(map, atlas, sec_id, x, f_start, y_bot_clip[x], focal, half_h,
                                    player->x, player->y, player->eye_z, player->angle, player->pitch, anim_time,
                                    rdx, rdy, floor_cos, floor_sin, floor_scroll_x, floor_scroll_y, floor_tex, sec_light, 0,
                                    entry_z[x], &hit_patch);
                if (x == center_x && center_y >= f_start && center_y <= y_bot_clip[x]) {
                    gr_set_aim_target((AimTarget){AIM_HIT_FLOOR, sec_id, -1, -1, hit_patch}, z);
                }
            }

            if (!is_portal) {
                int dy0 = (y_ceil > y_top_clip[x]) ? y_ceil : y_top_clip[x];
                int dy1 = (y_floor - 1 < y_bot_clip[x]) ? (y_floor - 1) : y_bot_clip[x];
                float wall_u, v_top, v_bot;
                gr_compute_wall_uv(w, world_u, orig_u0, full_len,
                                   cur_ceil_z - cur_floor_z, uv_sx, uv_sy,
                                   &wall_u, &v_top, &v_bot);

                gr_draw_vline_z(x, dy0, dy1, y_ceil_f, y_floor_f, z, sec_no_ceil, wall_u, v_top, v_bot, mid_tex, sr, sg, sb);
                if (x == center_x && center_y >= dy0 && center_y <= dy1) {
                    gr_set_aim_target((AimTarget){AIM_HIT_MID_WALL, sec_id, cur_wall_idx, -1, -1}, z);
                }

                int occ_y0 = (dy0 < 0) ? 0 : dy0;
                int occ_y1 = (y_bot_clip[x] >= HEIGHT) ? (HEIGHT - 1) : y_bot_clip[x];
                for (int y = occ_y0; y <= occ_y1; y++) {
                    if (z < zbuf[y * WIDTH + x]) zbuf[y * WIDTH + x] = z;
                }

                if (sec_no_ceil) {
                    if (y_ceil - 1 < y_bot_clip[x]) y_bot_clip[x] = y_ceil - 1;
                } else {
                    col_z[x] = z;
                    ceil_occlude_y[x] = HEIGHT;
                    y_top_clip[x] = HEIGHT;
                    y_bot_clip[x] = -1;
                }
            } else {
                int next_no_ceil = (next_sec->flags & SECTOR_FLAG_NO_CEILING) != 0;

                float nch_oz = nch_oz0 + t * (nch_oz1 - nch_oz0);
                float nfh_oz = nfh_oz0 + t * (nfh_oz1 - nfh_oz0);
                float ny_ceil_f  = half_h - nch_oz * focal;
                float ny_floor_f = half_h - nfh_oz * focal;
                int ny_ceil  = (int)ceilf(ny_ceil_f);
                int ny_floor = (int)ceilf(ny_floor_f);

                float next_ceil_z  = player->eye_z + nch_oz * z;
                float next_floor_z = player->eye_z + nfh_oz * z;

                int open_top = y_top_clip[x];

                if (!sec_no_ceil && !next_no_ceil) {
                    if (ny_ceil > y_ceil) {
                        int uy0 = (y_ceil > y_top_clip[x]) ? y_ceil : y_top_clip[x];
                        int uy1 = (ny_ceil - 1 < y_bot_clip[x]) ? (ny_ceil - 1) : y_bot_clip[x];
                        float wall_u, v_top, v_bot;
                        gr_compute_wall_uv(w, world_u, orig_u0, full_len,
                                           cur_ceil_z - next_ceil_z, uv_sx, uv_sy,
                                           &wall_u, &v_top, &v_bot);
                        gr_draw_vline_z(x, uy0, uy1, y_ceil_f, ny_ceil_f, z, sec_no_ceil, wall_u, v_top, v_bot, upper_tex, sr, sg, sb);
                        if (x == center_x && center_y >= uy0 && center_y <= uy1) {
                            gr_set_aim_target((AimTarget){AIM_HIT_UPPER_WALL, sec_id, cur_wall_idx, -1, -1}, z);
                        }
                        if (ny_ceil > open_top) open_top = ny_ceil;
                    } else if (y_ceil > open_top) {
                        open_top = y_ceil;
                    }
                } else if (sec_no_ceil && !next_no_ceil) {
                    if (y_ceil > ny_ceil) {
                        int uy0 = (ny_ceil > y_top_clip[x]) ? ny_ceil : y_top_clip[x];
                        int uy1 = (y_ceil - 1 < y_bot_clip[x]) ? (y_ceil - 1) : y_bot_clip[x];
                        float wall_u, v_top, v_bot;
                        gr_compute_wall_uv(w, world_u, orig_u0, full_len,
                                           next_ceil_z - cur_ceil_z, uv_sx, uv_sy,
                                           &wall_u, &v_top, &v_bot);
                        gr_draw_vline_z(x, uy0, uy1, ny_ceil_f, y_ceil_f, z, sec_no_ceil, wall_u, v_top, v_bot, upper_tex, sr, sg, sb);
                        if (x == center_x && center_y >= uy0 && center_y <= uy1) {
                            gr_set_aim_target((AimTarget){AIM_HIT_UPPER_WALL, sec_id, cur_wall_idx, -1, -1}, z);
                        }
                        if (ny_ceil > open_top) open_top = ny_ceil;
                    } else if (y_ceil > open_top) {
                        open_top = y_ceil;
                    }
                } else if (!sec_no_ceil && next_no_ceil) {
                    if (ceil_occlude_y[x] > open_top) open_top = ceil_occlude_y[x];
                }

                if (!sec_no_ceil && open_top > ceil_occlude_y[x]) {
                    ceil_occlude_y[x] = open_top;
                }

                if (y_floor > ny_floor) {
                    int ly0 = (ny_floor > y_top_clip[x]) ? ny_floor : y_top_clip[x];
                    int ly1 = (y_floor - 1 < y_bot_clip[x]) ? (y_floor - 1) : y_bot_clip[x];
                    float wall_u, v_top, v_bot;
                    gr_compute_wall_uv(w, world_u, orig_u0, full_len,
                                       next_floor_z - cur_floor_z, uv_sx, uv_sy,
                                       &wall_u, &v_top, &v_bot);
                    gr_draw_vline_z(x, ly0, ly1, ny_floor_f, y_floor_f, z, sec_no_ceil, wall_u, v_top, v_bot, lower_tex, sr, sg, sb);
                    if (x == center_x && center_y >= ly0 && center_y <= ly1) {
                        gr_set_aim_target((AimTarget){AIM_HIT_LOWER_WALL, sec_id, cur_wall_idx, -1, -1}, z);
                    }
                }

                int open_bot = ((y_floor > ny_floor) ? ny_floor : y_floor) - 1;
                if (open_bot > y_bot_clip[x]) open_bot = y_bot_clip[x];

                y_top_clip[x] = open_top;
                y_bot_clip[x] = open_bot;

                if (open_top <= open_bot) {
                    portal_col_open[x] = 1;
                    portal_col_z[x] = z;
                    if (x < portal_x0) portal_x0 = x;
                    if (x > portal_x1) portal_x1 = x;
                }
            }
        }

        if (is_portal && portal_x0 <= portal_x1) {
            float saved_entry_z[WIDTH];
            for (int x = portal_x0; x <= portal_x1; x++) {
                saved_entry_z[x] = entry_z[x];
                if (portal_col_open[x] && portal_col_z[x] > entry_z[x]) {
                    entry_z[x] = portal_col_z[x];
                }
            }

            if (cur_wall_idx < MAX_STACK_WALLS) wall_in_stack[cur_wall_idx] = 1;
            if (w->next_wall >= 0 && w->next_wall < MAX_STACK_WALLS) wall_in_stack[w->next_wall] = 1;

            gr_render_sector(map, player, atlas, anim_time, w->next_sector, sec_id, w->next_wall, portal_x0, portal_x1, depth + 1);

            if (cur_wall_idx < MAX_STACK_WALLS) wall_in_stack[cur_wall_idx] = 0;
            if (w->next_wall >= 0 && w->next_wall < MAX_STACK_WALLS) wall_in_stack[w->next_wall] = 0;

            for (int x = portal_x0; x <= portal_x1; x++) {
                entry_z[x] = saved_entry_z[x];
                if (portal_col_open[x]) {
                    y_top_clip[x] = HEIGHT;
                    y_bot_clip[x] = -1;
                }
            }
        }
    }

    for (int32_t p = 0; p < map->platform_count; p++) {
        if (map->platforms[p].sector_id == sec_id) {
            gr_render_platform(map, &map->platforms[p], p, player, atlas, sec_light, win_x0, win_x1, sec_top, sec_bot);
        }
    }
    if (sorted != local_sorted) free(sorted);
}

#endif // GR_SECTOR_H

