#ifndef RENDER_COLUMNS_H
#define RENDER_COLUMNS_H

#include <stdint.h>
#include <math.h>
#include "config.h"
#include "types.h"
#include "draw2d.h"
#include "textures.h"
#include "lights.h"

extern float zbuf[WIDTH * HEIGHT];
static int32_t *gr_patch_offsets;
static int32_t *gr_patch_indices;

static inline uint32_t sky_hash2(int x, int y) {
    uint32_t h = (uint32_t)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline int rc_point_in_poly(const Vec2 *verts, int count, float px, float py) {
    int inside = 0;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        Vec2 a = verts[j], b = verts[i];
        if (((a.y > py) != (b.y > py)) &&
            (px < (b.x - a.x) * (py - a.y) / (b.y - a.y + 1e-6f) + a.x)) {
            inside = !inside;
        }
    }
    return inside;
}

static inline void skybox_draw_column(
    int x, int y0, int y1, float player_angle, float player_pitch, float anim_time
) {
    if (x < 0 || x >= WIDTH || y0 > y1) return;
    if (y0 < 0) y0 = 0;
    if (y1 >= HEIGHT) y1 = HEIGHT - 1;

    const float TWO_PI = 6.2831853f;
    float half_w = WIDTH * 0.5f;
    float half_h = (HEIGHT * 0.5f) + player_pitch;
    float focal  = half_w / 0.85f;

    float col_ang = player_angle + atan2f((float)x - half_w, focal) + anim_time * 0.008f;
    float u_wrap  = col_ang * (2048.0f / TWO_PI);
    int sx_cell   = (int)floorf(u_wrap) & 2047;
    float sx_frac = u_wrap - floorf(u_wrap);

    int idx = y0 * WIDTH + x;
    for (int y = y0; y <= y1; y++, idx += WIDTH) {
        float dy      = half_h - (float)y;
        float v_ang   = atan2f(dy, focal);
        float horizon = 1.0f - fabsf(v_ang) * 0.90f;
        if (horizon < 0.0f) horizon = 0.0f;
        float h2 = horizon * horizon;

        float r = 4.0f  + 16.0f * h2;
        float g = 6.0f  + 20.0f * h2;
        float b = 14.0f + 40.0f * h2;

        if (dy > 0.0f) {
            float sky_fade = (dy < 70.0f) ? (dy / 70.0f) : 1.0f;
            float v_coord  = v_ang * (1024.0f / 1.5707963f);
            int sy_cell    = (int)floorf(v_coord);
            float sy_frac  = v_coord - floorf(v_coord);
            uint32_t h     = sky_hash2(sx_cell, sy_cell);

            if ((h & 2047u) < 28u) {
                float jx = 0.25f + 0.50f * ((float)((h >> 11) & 15u) / 15.0f);
                float jy = 0.25f + 0.50f * ((float)((h >> 15) & 15u) / 15.0f);
                float dx_c = sx_frac - jx;
                float dy_c = sy_frac - jy;
                float dist_sq = dx_c * dx_c + dy_c * dy_c;

                if (dist_sq < 0.18f) {
                    float core     = 1.0f - (dist_sq / 0.18f);
                    float speed    = 1.6f + (float)((h >> 19) & 7u) * 0.45f;
                    float phase    = (float)(h & 255u) * 0.1f;
                    float twinkle  = 0.62f + 0.26f * sinf(anim_time * speed + phase)
                                           + 0.12f * cosf(anim_time * speed * 1.7f - phase);
                    float base_mag = 0.45f + 0.55f * ((float)((h >> 22) & 15u) / 15.0f);
                    float lum      = 250.0f * core * base_mag * twinkle * sky_fade;

                    uint32_t tint = (h >> 26) & 3u;
                    r += lum * (tint == 1 ? 1.08f : (tint == 2 ? 0.80f : 0.96f));
                    g += lum * (tint == 2 ? 0.92f : 0.96f);
                    b += lum * (tint == 2 ? 1.12f : (tint == 1 ? 0.78f : 1.00f));
                }
            }
        }

        if (r > 255.0f) r = 255.0f;
        if (g > 255.0f) g = 255.0f;
        if (b > 255.0f) b = 255.0f;

        framebuffer[idx].r = (uint8_t)r;
        framebuffer[idx].g = (uint8_t)g;
        framebuffer[idx].b = (uint8_t)b;
        framebuffer[idx].a = 255;
    }
}

static inline void gr_draw_flat_column(
    const Map *map, const TextureAtlas *atlas, int32_t sec_id,
    int x, int y_start, int y_end, float focal, float half_h,
    float px, float py, float eye_z, float player_angle, float player_pitch, float anim_time,
    float rdx, float rdy, float tex_cos, float tex_sin,
    float scroll_x, float scroll_y,
    const Texture *tex, float sec_light, int is_ceiling,
    float min_z, int32_t *out_center_patch_idx
) {
    if (x < 0 || x >= WIDTH || y_start > y_end) return;
    if (y_start < 0) y_start = 0;
    if (y_end >= HEIGHT) y_end = HEIGHT - 1;
    if (y_start > y_end) return;

    if (!tex || !tex->pixels) {
        if (is_ceiling) {
            skybox_draw_column(x, y_start, y_end, player_angle, player_pitch, anim_time);
        }
        return;
    }

    float base_uv_mul = 1.0f;
    float h_origin    = 0.0f;
    float dh_dz       = 0.0f;
    int has_patches   = 0;

    if (map && sec_id >= 0 && sec_id < map->sector_count) {
        const Sector *sec = map->sectors + sec_id;
        uint32_t sflags = sec->flags;
        if (is_ceiling && (sflags & SECTOR_FLAG_BIG_CEILING)) base_uv_mul = 0.25f;
        if (!is_ceiling && (sflags & SECTOR_FLAG_BIG_FLOOR))  base_uv_mul = 0.25f;

        float base_z = is_ceiling ? sec->ceiling_z : sec->floor_z;
        float slope  = is_ceiling ? sec->ceiling_slope : sec->floor_slope;
        float sang   = is_ceiling ? sec->ceiling_slope_angle : sec->floor_slope_angle;

        if (fabsf(slope) >= 1e-6f && sec->wall_count > 0) {
            Vec2 ref = map->vertices[map->walls[sec->first_wall].v0];
            float sx = slope * cosf(sang);
            float sy = slope * sinf(sang);
            float plane_at_eye = base_z + (px - ref.x) * sx + (py - ref.y) * sy;
            h_origin = plane_at_eye - eye_z;
            dh_dz    = rdx * sx + rdy * sy;
        } else {
            h_origin = base_z - eye_z;
            dh_dz    = 0.0f;
        }

        if (gr_patch_offsets) {
            has_patches = gr_patch_offsets[sec_id] < gr_patch_offsets[sec_id + 1];
        } else {
            for (int32_t p = 0; p < map->patch_count; p++) {
                if (map->patches[p].sector_id == sec_id &&
                    map->patches[p].surface == is_ceiling) {
                    has_patches = 1;
                    break;
                }
            }
        }
    }

    float h_focal     = h_origin * focal;
    float slope_focal = dh_dz * focal;
    int has_lights    = (g_lights.count > 0);
    int idx           = y_start * WIDTH + x;

    for (int y = y_start; y <= y_end; y++, idx += WIDTH) {
        float denom = (half_h - (float)y) - slope_focal;
        float row_z = (h_focal * denom > 0.001f) ? (h_focal / denom) : 60.0f;
        if (row_z < min_z - 1e-3f) continue;
        if (row_z > 60.0f) row_z = 60.0f;
        if (row_z >= zbuf[idx] - 1e-4f) continue;

        zbuf[idx] = row_z;

        float wx = px + rdx * row_z;
        float wy = py + rdy * row_z;

        const Texture *use_tex = tex;
        float use_uv_mul       = base_uv_mul;
        int32_t hit_patch      = -1;

        if (has_patches && atlas) {
            int32_t first_patch = gr_patch_offsets ? gr_patch_offsets[sec_id] : 0;
            int32_t last_patch = gr_patch_offsets ? gr_patch_offsets[sec_id + 1] : map->patch_count;
            for (int32_t k = last_patch - 1; k >= first_patch; k--) {
                int32_t p = gr_patch_offsets ? gr_patch_indices[k] : k;
                const SurfacePatch *sp = &map->patches[p];
                if (sp->sector_id != sec_id) continue;
                if (sp->sector_id == sec_id && sp->surface == is_ceiling) {
                    if (rc_point_in_poly(sp->verts, sp->vert_count, wx, wy)) {
                        const Texture *pt = textures_get(atlas, sp->tex_id);
                        if (pt && pt->pixels) {
                            use_tex    = pt;
                            use_uv_mul = (sp->flags & PATCH_FLAG_BIG_TEX) ? 0.25f : 1.0f;
                            hit_patch  = p;
                        }
                        break;
                    }
                }
            }
        }

        if (out_center_patch_idx && x == WIDTH / 2 && y == HEIGHT / 2) {
            *out_center_patch_idx = hit_patch;
        }

        float u = ((wx * tex_cos - wy * tex_sin) + scroll_x) * use_uv_mul;
        float v = ((wx * tex_sin + wy * tex_cos) + scroll_y) * use_uv_mul;

        int tx = ((int)floorf(u * (float)TEX_W)) & TEX_MASK;
        int ty = ((int)floorf(v * (float)TEX_H)) & TEX_MASK;
        uint32_t pixel = use_tex->pixels[(ty << use_tex->width_shift) + tx];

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

#endif // RENDER_COLUMNS_H
