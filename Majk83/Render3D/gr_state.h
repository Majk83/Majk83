#ifndef GR_STATE_H
#define GR_STATE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "config.h"
#include "types.h"
#include "draw2d.h"
#include "player.h"
#include "textures.h"
#include "lights.h"
#include "render_columns.h"

#define FOV_SCALE 0.85f
#define NEAR_Z 0.15f
#define MAX_PORTAL_DEPTH 32
#define MAX_SECTOR_WALLS 256
#define MAX_STACK_WALLS 4096
#define MAX_TRACKED_SECTORS 16384

#ifndef WALL_FLAG_STRETCH_TEX
#define WALL_FLAG_STRETCH_TEX 1
#endif

#ifndef ENTITY_TYPE_DECAL
#define ENTITY_TYPE_DECAL 4
#endif

typedef enum {
    AIM_HIT_NONE = 0,
    AIM_HIT_MID_WALL,
    AIM_HIT_UPPER_WALL,
    AIM_HIT_LOWER_WALL,
    AIM_HIT_FLOOR,
    AIM_HIT_CEILING,
    AIM_HIT_PLATFORM_SIDE,
    AIM_HIT_PLATFORM_TOP,
    AIM_HIT_PLATFORM_BOTTOM,
    AIM_HIT_DECAL
} AimHitType;

typedef struct {
    AimHitType type;
    int32_t sector_id;
    int32_t wall_idx;
    int32_t plat_idx;
    int32_t patch_idx;
} AimTarget;

static AimTarget g_aim_target;
static float g_aim_target_depth;

static inline void gr_set_aim_target(AimTarget target, float depth) {
    if (depth < g_aim_target_depth) {
        g_aim_target = target;
        g_aim_target_depth = depth;
    }
}

static int y_top_clip[WIDTH];
static int y_bot_clip[WIDTH];
static int ceil_occlude_y[WIDTH];
static float col_z[WIDTH];
static float entry_z[WIDTH];
float zbuf[WIDTH * HEIGHT];
static uint8_t wall_in_stack[MAX_STACK_WALLS];
static uint8_t sector_visited[MAX_TRACKED_SECTORS];

typedef struct {
    int32_t index;
    float sort_dist;
} SortItem;

static inline int gr_cmp_f2b(const void *a, const void *b) {
    const SortItem *sa = (const SortItem *)a;
    const SortItem *sb = (const SortItem *)b;
    return (sa->sort_dist > sb->sort_dist) - (sa->sort_dist < sb->sort_dist);
}

static inline float gr_eval_floor_z(const Map *map, int32_t sec_id, float x, float y) {
    if (!map || sec_id < 0 || sec_id >= map->sector_count) return 0.0f;
    const Sector *sec = map->sectors + sec_id;
    if (fabsf(sec->floor_slope) < 1e-6f || sec->wall_count <= 0) return sec->floor_z;
    Vec2 ref = map->vertices[map->walls[sec->first_wall].v0];
    float proj = (x - ref.x) * cosf(sec->floor_slope_angle) + (y - ref.y) * sinf(sec->floor_slope_angle);
    return sec->floor_z + proj * sec->floor_slope;
}

static inline float gr_eval_ceil_z(const Map *map, int32_t sec_id, float x, float y) {
    if (!map || sec_id < 0 || sec_id >= map->sector_count) return 0.0f;
    const Sector *sec = map->sectors + sec_id;
    if (fabsf(sec->ceiling_slope) < 1e-6f || sec->wall_count <= 0) return sec->ceiling_z;
    Vec2 ref = map->vertices[map->walls[sec->first_wall].v0];
    float proj = (x - ref.x) * cosf(sec->ceiling_slope_angle) + (y - ref.y) * sinf(sec->ceiling_slope_angle);
    return sec->ceiling_z + proj * sec->ceiling_slope;
}

static inline int gr_point_in_poly(const Vec2 *verts, int count, float px, float py) {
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

static inline int32_t gr_find_camera_sector(const Map *map, float px, float py, float eye_z, int32_t fallback) {
    if (!map || map->sector_count <= 0) return fallback;
    float foot_z = eye_z - PLAYER_EYE_HEIGHT;

    if (fallback >= 0 && fallback < map->sector_count &&
        player_point_in_sector(map, fallback, px + 0.00013f, py + 0.00017f) &&
        foot_z >= player_eval_floor_z(map, fallback, px, py) - PLAYER_CROUCH_HEIGHT &&
        eye_z <= player_eval_ceil_z(map, fallback, px, py) + 0.01f) {
        return fallback;
    }

    int32_t best_sector = -1;
    float best_floor = -1e30f;
    for (int32_t s = 0; s < map->sector_count; s++) {
        if (!player_point_in_sector(map, s, px + 0.00013f, py + 0.00017f)) continue;
        float floor_z = player_eval_floor_z(map, s, px, py);
        float ceiling_z = player_eval_ceil_z(map, s, px, py);
        if (foot_z < floor_z - PLAYER_CROUCH_HEIGHT || eye_z > ceiling_z + 0.01f) continue;
        if (floor_z > best_floor) {
            best_sector = s;
            best_floor = floor_z;
        }
    }
    return (best_sector >= 0) ? best_sector : fallback;
}

static inline void gr_compute_wall_uv(
    const Wall *w, float world_u, float orig_u0, float full_len,
    float z_height, float uv_sx, float uv_sy,
    float *out_u, float *out_v_top, float *out_v_bot
) {
    (void)orig_u0;
    (void)full_len;
    float big_mul = (w->flags & WALL_FLAG_STRETCH_TEX) ? 0.25f : 1.0f;
    *out_u     = world_u * uv_sx * big_mul + w->uv_offset_x;
    *out_v_top = w->uv_offset_y;
    *out_v_bot = w->uv_offset_y + z_height * uv_sy * big_mul;
}

static inline void gr_draw_vline_z(
    int x, int y0, int y1, float raw_y_top, float raw_y_bot,
    float z, int test_z, float u_coord, float v_top, float v_bot,
    const Texture *tex, float sr, float sg, float sb
) {
    if (x < 0 || x >= WIDTH || y0 > y1 || !tex || !tex->pixels) return;
    if (y0 < 0) y0 = 0;
    if (y1 >= HEIGHT) y1 = HEIGHT - 1;
    if (y0 > y1) return;

    if (sr > 1.0f) sr = 1.0f; else if (sr < 0.0f) sr = 0.0f;
    if (sg > 1.0f) sg = 1.0f; else if (sg < 0.0f) sg = 0.0f;
    if (sb > 1.0f) sb = 1.0f; else if (sb < 0.0f) sb = 0.0f;

    float span_y = raw_y_bot - raw_y_top;
    if (span_y < 1e-4f) span_y = 1e-4f;

    int tx = ((int)floorf(u_coord * (float)TEX_W)) & TEX_MASK;
    float dv = (v_bot - v_top) / span_y;
    float v = v_top + ((float)y0 - raw_y_top) * dv;

    const uint32_t *tex_pixels = tex->pixels;
    int shift = tex->width_shift;
    int idx = y0 * WIDTH + x;

    for (int y = y0; y <= y1; y++, idx += WIDTH, v += dv) {
        if (test_z && z >= zbuf[idx] - 1e-4f) continue;
        zbuf[idx] = z;

        int ty = ((int)floorf(v * (float)TEX_H)) & TEX_MASK;
        uint32_t pixel = tex_pixels[(ty << shift) + tx];
        framebuffer[idx].r = (uint8_t)(((pixel >> 16) & 0xFF) * sr);
        framebuffer[idx].g = (uint8_t)(((pixel >> 8) & 0xFF) * sg);
        framebuffer[idx].b = (uint8_t)((pixel & 0xFF) * sb);
        framebuffer[idx].a = 255;
    }
}

#endif // GR_STATE_H
