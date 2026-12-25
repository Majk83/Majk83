#ifndef CORE_LIGHTS_H
#define CORE_LIGHTS_H

#include <stdint.h>
#include <math.h>
#include "types.h"

#define ENTITY_TYPE_LIGHT_STATIC  2
#define ENTITY_TYPE_LIGHT_FLICKER 3

#define MAX_ACTIVE_LIGHTS       255
#define MAX_LIGHT_OCCLUDERS     256
#define MAX_LIGHTS_PER_SECTOR   255
#define MAX_CACHED_SECTORS      16384
#define MAX_LIGHT_PORTAL_PATHS  64
#define MAX_LIGHT_PORTAL_DEPTH  8
#define DEFAULT_LIGHT_RADIUS    4.5f
#define DEFAULT_LIGHT_INTENSITY 1.35f
#define MAX_LIGHT_CULL_DIST     36.0f
#define LIGHT_STYLE_COUNT       9
#define LIGHT_PORTAL_BLEND      0.78f

typedef struct {
    const char *name;
    float r, g, b;
    uint8_t ui_r, ui_g, ui_b;
} LightPreset;

static const LightPreset g_light_presets[LIGHT_STYLE_COUNT] = {
    { "Warm White",   1.00f, 0.95f, 0.85f, 255, 240, 170 },
    { "Blood Red",    1.00f, 0.15f, 0.12f, 255,  60,  55 },
    { "Cyber Blue",   0.18f, 0.50f, 1.00f,  70, 150, 255 },
    { "Toxic Green",  0.20f, 1.00f, 0.30f,  70, 255,  95 },
    { "Torch Fire",   1.00f, 0.52f, 0.12f, 255, 145,  45 },
    { "Neon Purple",  0.88f, 0.22f, 1.00f, 225,  80, 255 },
    { "Ice Cyan",     0.15f, 0.95f, 0.92f,  60, 245, 235 },
    { "Alarm Siren",  1.00f, 0.15f, 0.15f, 255,  50, 180 },
    { "RGB Rainbow",  1.00f, 0.50f, 0.50f, 255, 120, 220 }
};

typedef struct {
    float ax, ay;
    float sx, sy;
} LightSeg;

typedef struct {
    int32_t target_sector;
    int32_t depth;
    LightSeg segments[MAX_LIGHT_PORTAL_DEPTH];
} LightPortalPath;

typedef struct {
    float x;
    float y;
    float z;
    float radius;
    float inv_radius;
    float radius_sq;
    float r;
    float g;
    float b;
    int32_t sector_id;

    LightSeg occluders[MAX_LIGHT_OCCLUDERS];
    int occluder_count;

    LightPortalPath paths[MAX_LIGHT_PORTAL_PATHS];
    int path_count;
} ActiveLight;

typedef struct {
    uint8_t light_indices[MAX_LIGHTS_PER_SECTOR];
    uint8_t path_indices[MAX_LIGHTS_PER_SECTOR];
    uint8_t count;
} SectorLightBucket;

typedef struct {
    ActiveLight items[MAX_ACTIVE_LIGHTS];
    int count;
    SectorLightBucket buckets[MAX_CACHED_SECTORS];
    int cached_sectors;
    int dropped_lights;
    int dropped_paths;
    int dropped_occluders;
    int dropped_sector_assignments;
} LightScene;

static LightScene g_lights;

static inline int lights_sector_has_any(int32_t sec_id) {
    if (g_lights.count <= 0) return 0;
    if (sec_id >= 0 && sec_id < g_lights.cached_sectors) {
        return g_lights.buckets[sec_id].count > 0;
    }
    return 1;
}

static inline void lights_hsv_to_rgb(float h, float *out_r, float *out_g, float *out_b) {
    h = h - floorf(h);
    float x = h * 6.0f;
    int i = (int)x;
    float f = x - (float)i;
    float q = 1.0f - f;

    switch (i % 6) {
        case 0: *out_r = 1.0f; *out_g = f;    *out_b = 0.0f; break;
        case 1: *out_r = q;    *out_g = 1.0f; *out_b = 0.0f; break;
        case 2: *out_r = 0.0f; *out_g = 1.0f; *out_b = f;    break;
        case 3: *out_r = 0.0f; *out_g = q;    *out_b = 1.0f; break;
        case 4: *out_r = f;    *out_g = 0.0f; *out_b = 1.0f; break;
        default:*out_r = 1.0f; *out_g = 0.0f; *out_b = q;    break;
    }
}

static inline float lights_compute_flicker(int index, float time) {
    float phase = (float)index * 2.37f;
    float wave = 0.80f + 0.20f * sinf(time * 14.0f + phase) * cosf(time * 31.0f + phase * 0.5f);

    int tick = (int)(time * 18.0f) + index * 17;
    int hash = ((tick * 73856093) ^ (index * 19349663)) & 31;
    if (hash < 3) wave *= 0.25f;
    return wave;
}

static inline int32_t lights_find_sector(const Map *map, float px, float py) {
    if (!map) return -1;
    for (int32_t s = map->sector_count - 1; s >= 0; s--) {
        const Sector *sec = &map->sectors[s];
        int inside = 0;
        for (int32_t i = 0; i < sec->wall_count; i++) {
            const Wall *w = &map->walls[sec->first_wall + i];
            Vec2 a = map->vertices[w->v0];
            Vec2 b = map->vertices[w->v1];
            if (((a.y > py) != (b.y > py)) &&
                (px < (b.x - a.x) * (py - a.y) / (b.y - a.y + 1e-6f) + a.x)) {
                inside = !inside;
            }
        }
        if (inside) return s;
    }
    return -1;
}

static inline float lights_point_seg_dist_sq(float px, float py, float ax, float ay, float sx, float sy) {
    float len_sq = sx * sx + sy * sy;
    float t = (len_sq > 1e-6f) ? (((px - ax) * sx + (py - ay) * sy) / len_sq) : 0.0f;
    if (t < 0.0f) t = 0.0f;
    else if (t > 1.0f) t = 1.0f;
    float dx = px - (ax + t * sx);
    float dy = py - (ay + t * sy);
    return dx * dx + dy * dy;
}

static inline int lights_ray_hits_seg(
    float ax, float ay, float rx, float ry,
    float cx, float cy, float sx, float sy
) {
    float denom = rx * sy - ry * sx;
    if (fabsf(denom) < 1e-6f) return 0;
    float inv_d = 1.0f / denom;
    float qpx = cx - ax;
    float qpy = cy - ay;
    float t = (qpx * sy - qpy * sx) * inv_d;
    if (t <= 0.002f || t >= 0.998f) return 0;
    float u = (qpx * ry - qpy * rx) * inv_d;
    return (u >= -0.001f && u <= 1.001f);
}

static inline void lights_bucket_add(int32_t sec_id, uint8_t light_idx, uint8_t path_idx) {
    if (sec_id < 0 || sec_id >= g_lights.cached_sectors) return;
    SectorLightBucket *b = &g_lights.buckets[sec_id];
    for (int i = 0; i < b->count; i++) {
        if (b->light_indices[i] == light_idx) return;
    }
    if (b->count < MAX_LIGHTS_PER_SECTOR) {
        b->light_indices[b->count] = light_idx;
        b->path_indices[b->count] = path_idx;
        b->count++;
    } else {
        g_lights.dropped_sector_assignments++;
    }
}

static inline void lights_collect_sector_occluders(const Map *map, ActiveLight *al, int32_t sec_id) {
    if (!map || sec_id < 0 || sec_id >= map->sector_count) return;
    const Sector *sec = &map->sectors[sec_id];
    for (int32_t i = 0; i < sec->wall_count; i++) {
        const Wall *w = &map->walls[sec->first_wall + i];
        if (w->next_sector >= 0) continue;
        Vec2 a = map->vertices[w->v0];
        Vec2 b = map->vertices[w->v1];
        float sx = b.x - a.x;
        float sy = b.y - a.y;
        if (lights_point_seg_dist_sq(al->x, al->y, a.x, a.y, sx, sy) < al->radius_sq) {
            if (al->occluder_count < MAX_LIGHT_OCCLUDERS) {
                al->occluders[al->occluder_count++] = (LightSeg){ a.x, a.y, sx, sy };
            } else {
                g_lights.dropped_occluders++;
            }
        }
    }
}

static inline void lights_prepare(const Map *map, float anim_time, float cam_x, float cam_y) {
    g_lights.count = 0;
    g_lights.cached_sectors = 0;
    g_lights.dropped_lights = 0;
    g_lights.dropped_paths = 0;
    g_lights.dropped_occluders = 0;
    g_lights.dropped_sector_assignments = 0;
    if (!map || !map->entities) return;

    int32_t cache_n = (map->sector_count < MAX_CACHED_SECTORS) ? map->sector_count : MAX_CACHED_SECTORS;
    for (int32_t s = 0; s < cache_n; s++) {
        g_lights.buckets[s].count = 0;
    }
    g_lights.cached_sectors = cache_n;

    for (int32_t i = 0; i < map->entity_count; i++) {
        const Entity *e = &map->entities[i];
        if (e->type_id != ENTITY_TYPE_LIGHT_STATIC && e->type_id != ENTITY_TYPE_LIGHT_FLICKER) {
            continue;
        }

        float radius = (e->angle > 0.1f) ? e->angle : DEFAULT_LIGHT_RADIUS;
        float cdx = e->x - cam_x;
        float cdy = e->y - cam_y;
        float max_d = MAX_LIGHT_CULL_DIST + radius;
        if ((cdx * cdx + cdy * cdy) > (max_d * max_d)) continue;
        if (g_lights.count >= MAX_ACTIVE_LIGHTS) {
            g_lights.dropped_lights++;
            continue;
        }

        float intensity = (e->tag > 0) ? ((float)e->tag / 100.0f) : DEFAULT_LIGHT_INTENSITY;
        uint16_t style = e->flags % LIGHT_STYLE_COUNT;

        float lr = g_light_presets[style].r;
        float lg = g_light_presets[style].g;
        float lb = g_light_presets[style].b;

        if (style == 4) {
            float pulse = 0.85f + 0.15f * sinf(anim_time * 9.5f + (float)i * 1.7f)
                                + 0.08f * cosf(anim_time * 23.0f + (float)i);
            intensity *= pulse;
        } else if (style == 7) {
            float s = sinf(anim_time * 7.0f + (float)i * 1.1f);
            float p = 0.35f + 0.65f * fabsf(s);
            if (s >= 0.0f) { lr = 1.0f * p; lg = 0.08f * p; lb = 0.08f * p; }
            else           { lr = 0.08f * p; lg = 0.35f * p; lb = 1.0f * p; }
        } else if (style == 8) {
            lights_hsv_to_rgb(anim_time * 0.35f + (float)i * 0.19f, &lr, &lg, &lb);
        }

        if (e->type_id == ENTITY_TYPE_LIGHT_FLICKER) {
            intensity *= lights_compute_flicker(i, anim_time);
        }

        int32_t sec_id = e->sector_id;
        if (sec_id < 0 || sec_id >= map->sector_count) {
            sec_id = lights_find_sector(map, e->x, e->y);
        }

        uint8_t l_idx = (uint8_t)g_lights.count++;
        ActiveLight *al = &g_lights.items[l_idx];
        al->x = e->x;
        al->y = e->y;
        al->z = e->z;
        al->radius = radius;
        al->inv_radius = 1.0f / radius;
        al->radius_sq = radius * radius;
        al->r = lr * intensity;
        al->g = lg * intensity;
        al->b = lb * intensity;
        al->sector_id = sec_id;
        al->occluder_count = 0;
        al->path_count = 0;

        if (sec_id >= 0 && sec_id < map->sector_count) {
            lights_bucket_add(sec_id, l_idx, 0);
            lights_collect_sector_occluders(map, al, sec_id);

            al->paths[0].target_sector = sec_id;
            al->paths[0].depth = 0;
            al->path_count = 1;

            for (int path_idx = 0; path_idx < al->path_count; path_idx++) {
                const LightPortalPath *path = &al->paths[path_idx];
                if (path->depth >= MAX_LIGHT_PORTAL_DEPTH) continue;
                const Sector *cur_sec = &map->sectors[path->target_sector];
                for (int32_t w_i = 0; w_i < cur_sec->wall_count; w_i++) {
                    const Wall *w = &map->walls[cur_sec->first_wall + w_i];
                    int32_t ns = w->next_sector;
                    if (ns < 0 || ns >= map->sector_count || ns == path->target_sector) continue;

                    int seen = 0;
                    for (int p = 0; p < al->path_count; p++) {
                        if (al->paths[p].target_sector == ns) { seen = 1; break; }
                    }
                    if (seen) continue;

                    Vec2 a = map->vertices[w->v0];
                    Vec2 b = map->vertices[w->v1];
                    float sx = b.x - a.x;
                    float sy = b.y - a.y;
                    if (lights_point_seg_dist_sq(al->x, al->y, a.x, a.y, sx, sy) >= al->radius_sq) continue;

                    if (al->path_count >= MAX_LIGHT_PORTAL_PATHS) {
                        g_lights.dropped_paths++;
                        continue;
                    }

                    uint8_t next_path_idx = (uint8_t)al->path_count;
                    LightPortalPath *next_path = &al->paths[al->path_count++];
                    *next_path = *path;
                    next_path->target_sector = ns;
                    next_path->segments[path->depth] = (LightSeg){a.x, a.y, sx, sy};
                    next_path->depth = path->depth + 1;
                    lights_bucket_add(ns, l_idx, next_path_idx);
                    lights_collect_sector_occluders(map, al, ns);
                }
            }
        }
    }
}

static inline int lights_check_los_fast(
    const ActiveLight *l, const LightPortalPath *path, float rx, float ry, float *out_blend
) {
    *out_blend = 1.0f;
    for (int p = 0; p < path->depth; p++) {
        const LightSeg *portal = &path->segments[p];
        if (!lights_ray_hits_seg(l->x, l->y, rx, ry,
                                 portal->ax, portal->ay, portal->sx, portal->sy)) return 0;
    }
    if (path->depth > 0) *out_blend = powf(LIGHT_PORTAL_BLEND, (float)path->depth);

    for (int i = 0; i < l->occluder_count; i++) {
        const LightSeg *os = &l->occluders[i];
        if (lights_ray_hits_seg(l->x, l->y, rx, ry, os->ax, os->ay, os->sx, os->sy)) {
            return 0;
        }
    }
    return 1;
}

static inline void lights_eval_point(
    const Map *map, int32_t target_sec, float wx, float wy,
    float *out_r, float *out_g, float *out_b
) {
    (void)map;
    float sr = 0.0f, sg = 0.0f, sb = 0.0f;

    if (target_sec >= 0 && target_sec < g_lights.cached_sectors) {
        const SectorLightBucket *bucket = &g_lights.buckets[target_sec];
        for (int b = 0; b < bucket->count; b++) {
            const ActiveLight *l = &g_lights.items[bucket->light_indices[b]];
            float rx = wx - l->x;
            float ry = wy - l->y;
            float dist_sq = rx * rx + ry * ry;

            if (dist_sq < l->radius_sq) {
                float blend = 1.0f;
                const LightPortalPath *path = &l->paths[bucket->path_indices[b]];
                if (!lights_check_los_fast(l, path, rx, ry, &blend)) continue;
                float falloff = 1.0f - (sqrtf(dist_sq) * l->inv_radius);
                float atten = falloff * falloff * blend;
                sr += l->r * atten;
                sg += l->g * atten;
                sb += l->b * atten;
            }
        }
    } else {
        for (int i = 0; i < g_lights.count; i++) {
            const ActiveLight *l = &g_lights.items[i];
            float rx = wx - l->x;
            float ry = wy - l->y;
            float dist_sq = rx * rx + ry * ry;
            if (dist_sq < l->radius_sq) {
                float falloff = 1.0f - (sqrtf(dist_sq) * l->inv_radius);
                float atten = falloff * falloff;
                sr += l->r * atten;
                sg += l->g * atten;
                sb += l->b * atten;
            }
        }
    }

    *out_r = sr;
    *out_g = sg;
    *out_b = sb;
}

#endif // CORE_LIGHTS_H

