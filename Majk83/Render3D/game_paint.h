#ifndef GAME_PAINT_H
#define GAME_PAINT_H

#include <windows.h>
#include <stdio.h>
#include "types.h"
#include "textures.h"
#include "game_renderer.h"

static inline int32_t gp_cycle_tex(int32_t cur, int delta, int32_t count) {
    if (count <= 0) return 0;
    if (cur < 0) cur = 0;
    int32_t next = (cur + delta) % count;
    if (next < 0) next += count;
    return next;
}

static inline void gp_scale_decal(Map *map, float delta) {
    if (!map || g_aim_target.type != AIM_HIT_DECAL) return;
    int32_t idx = g_aim_target.wall_idx;
    if (idx < 0 || idx >= map->entity_count) return;
    Entity *e = &map->entities[idx];
    float s = (e->angle > 0.05f) ? e->angle : 1.0f;
    s += delta;
    if (s < 0.25f) s = 0.25f;
    if (s > 5.0f)  s = 5.0f;
    e->angle = s;
}

static inline void gp_move_decal_z(Map *map, float delta) {
    if (!map || g_aim_target.type != AIM_HIT_DECAL) return;
    int32_t idx = g_aim_target.wall_idx;
    if (idx < 0 || idx >= map->entity_count) return;
    map->entities[idx].z += delta;
}

static inline void gp_toggle_wall_fit(Map *map) {
    if (!map) return;
    if ((g_aim_target.type == AIM_HIT_MID_WALL ||
         g_aim_target.type == AIM_HIT_UPPER_WALL ||
         g_aim_target.type == AIM_HIT_LOWER_WALL) &&
        g_aim_target.wall_idx >= 0 && g_aim_target.wall_idx < map->wall_count) {
        map->walls[g_aim_target.wall_idx].flags ^= WALL_FLAG_STRETCH_TEX;
    } else if (g_aim_target.type == AIM_HIT_FLOOR) {
        if (g_aim_target.patch_idx >= 0 && g_aim_target.patch_idx < map->patch_count) {
            map->patches[g_aim_target.patch_idx].flags ^= PATCH_FLAG_BIG_TEX;
        } else if (g_aim_target.sector_id >= 0 && g_aim_target.sector_id < map->sector_count) {
            map->sectors[g_aim_target.sector_id].flags ^= SECTOR_FLAG_BIG_FLOOR;
        }
    } else if (g_aim_target.type == AIM_HIT_CEILING) {
        if (g_aim_target.patch_idx >= 0 && g_aim_target.patch_idx < map->patch_count) {
            map->patches[g_aim_target.patch_idx].flags ^= PATCH_FLAG_BIG_TEX;
        } else if (g_aim_target.sector_id >= 0 && g_aim_target.sector_id < map->sector_count) {
            map->sectors[g_aim_target.sector_id].flags ^= SECTOR_FLAG_BIG_CEILING;
        }
    } else if ((g_aim_target.type == AIM_HIT_PLATFORM_SIDE ||
                g_aim_target.type == AIM_HIT_PLATFORM_TOP ||
                g_aim_target.type == AIM_HIT_PLATFORM_BOTTOM) &&
               g_aim_target.plat_idx >= 0 && g_aim_target.plat_idx < map->platform_count) {
        map->platforms[g_aim_target.plat_idx].flags ^= PLAT_FLAG_BIG_TEX;
    }
}

static inline void gp_apply_paint(Map *map, const TextureAtlas *atlas, int tex_delta, int light_delta) {
    if (!map || !atlas || g_aim_target.type == AIM_HIT_NONE) return;

    int32_t tex_count = (atlas->count > 0) ? atlas->count : 1;

    if (light_delta != 0 && g_aim_target.sector_id >= 0 && g_aim_target.sector_id < map->sector_count) {
        Sector *sec = map->sectors + g_aim_target.sector_id;
        int lv = (int)sec->light_level + light_delta;
        if (lv < 20) lv = 20;
        if (lv > 255) lv = 255;
        sec->light_level = (uint8_t)lv;
    }

    if (tex_delta != 0) {
        if (g_aim_target.type == AIM_HIT_DECAL &&
            g_aim_target.wall_idx >= 0 && g_aim_target.wall_idx < map->entity_count) {
            Entity *e = &map->entities[g_aim_target.wall_idx];
            e->tag = (uint16_t)gp_cycle_tex((int32_t)e->tag, tex_delta, tex_count);
        } else if (g_aim_target.type == AIM_HIT_FLOOR) {
            if (g_aim_target.patch_idx >= 0 && g_aim_target.patch_idx < map->patch_count) {
                SurfacePatch *sp = map->patches + g_aim_target.patch_idx;
                sp->tex_id = gp_cycle_tex(sp->tex_id, tex_delta, tex_count);
            } else if (g_aim_target.sector_id >= 0 && g_aim_target.sector_id < map->sector_count) {
                Sector *sec = map->sectors + g_aim_target.sector_id;
                sec->floor_tex = gp_cycle_tex(sec->floor_tex, tex_delta, tex_count);
            }
        } else if (g_aim_target.type == AIM_HIT_CEILING) {
            if (g_aim_target.patch_idx >= 0 && g_aim_target.patch_idx < map->patch_count) {
                SurfacePatch *sp = map->patches + g_aim_target.patch_idx;
                sp->tex_id = gp_cycle_tex(sp->tex_id, tex_delta, tex_count);
            } else if (g_aim_target.sector_id >= 0 && g_aim_target.sector_id < map->sector_count) {
                Sector *sec = map->sectors + g_aim_target.sector_id;
                sec->ceiling_tex = gp_cycle_tex(sec->ceiling_tex, tex_delta, tex_count);
            }
        } else if (g_aim_target.type == AIM_HIT_PLATFORM_SIDE &&
                   g_aim_target.plat_idx >= 0 && g_aim_target.plat_idx < map->platform_count) {
            Platform *pl = map->platforms + g_aim_target.plat_idx;
            int32_t s = g_aim_target.wall_idx;
            if (s >= 0 && s < pl->vert_count) {
                pl->side_tex[s] = gp_cycle_tex(pl->side_tex[s], tex_delta, tex_count);
            }
        } else if (g_aim_target.type == AIM_HIT_PLATFORM_TOP &&
                   g_aim_target.plat_idx >= 0 && g_aim_target.plat_idx < map->platform_count) {
            Platform *pl = map->platforms + g_aim_target.plat_idx;
            pl->top_tex = gp_cycle_tex(pl->top_tex, tex_delta, tex_count);
        } else if (g_aim_target.type == AIM_HIT_PLATFORM_BOTTOM &&
                   g_aim_target.plat_idx >= 0 && g_aim_target.plat_idx < map->platform_count) {
            Platform *pl = map->platforms + g_aim_target.plat_idx;
            pl->bottom_tex = gp_cycle_tex(pl->bottom_tex, tex_delta, tex_count);
        } else if (g_aim_target.wall_idx >= 0 && g_aim_target.wall_idx < map->wall_count) {
            Wall *w = map->walls + g_aim_target.wall_idx;
            if (g_aim_target.type == AIM_HIT_MID_WALL) {
                w->middle_tex = gp_cycle_tex(w->middle_tex, tex_delta, tex_count);
            } else if (g_aim_target.type == AIM_HIT_UPPER_WALL) {
                w->upper_tex = gp_cycle_tex(w->upper_tex, tex_delta, tex_count);
            } else if (g_aim_target.type == AIM_HIT_LOWER_WALL) {
                w->lower_tex = gp_cycle_tex(w->lower_tex, tex_delta, tex_count);
            }
        }
    }
}

static inline void gp_update_window_title(HWND hwnd, const Map *map) {
    char buf[256];
    char scale_buf[32] = "";
    char hit_detail[48] = "";
    char limits_buf[80] = "";
    const char *hit_name = "None";
    const char *scale_str = "";
    int32_t tex_id = -1;
    uint8_t light = 0;

    if (g_aim_target.sector_id >= 0 && g_aim_target.sector_id < map->sector_count) {
        light = map->sectors[g_aim_target.sector_id].light_level;
    }

    if (g_aim_target.type == AIM_HIT_DECAL &&
        g_aim_target.wall_idx >= 0 && g_aim_target.wall_idx < map->entity_count) {
        const Entity *e = &map->entities[g_aim_target.wall_idx];
        hit_name = "Decal";
        tex_id = (int32_t)e->tag;
        snprintf(scale_buf, sizeof(scale_buf), " [%.2fx, Z:%.2f]", (e->angle > 0.05f) ? e->angle : 1.0f, e->z);
        scale_str = scale_buf;
    } else if ((g_aim_target.type == AIM_HIT_MID_WALL ||
                g_aim_target.type == AIM_HIT_UPPER_WALL ||
                g_aim_target.type == AIM_HIT_LOWER_WALL) &&
               g_aim_target.wall_idx >= 0 && g_aim_target.wall_idx < map->wall_count) {
        const Wall *w = &map->walls[g_aim_target.wall_idx];
        snprintf(hit_detail, sizeof(hit_detail), " [Sector %d Wall %d]",
                 g_aim_target.sector_id, g_aim_target.wall_idx);
        scale_str = (w->flags & WALL_FLAG_STRETCH_TEX) ? " [4x]" : " [1x]";
        if (g_aim_target.type == AIM_HIT_MID_WALL) {
            hit_name = "Mid Wall";
            tex_id = w->middle_tex;
        } else if (g_aim_target.type == AIM_HIT_UPPER_WALL) {
            hit_name = "Upper Step";
            tex_id = w->upper_tex;
        } else {
            hit_name = "Lower Step";
            tex_id = w->lower_tex;
        }
    } else if (g_aim_target.type == AIM_HIT_FLOOR) {
        if (g_aim_target.patch_idx >= 0 && g_aim_target.patch_idx < map->patch_count) {
            const SurfacePatch *sp = &map->patches[g_aim_target.patch_idx];
            hit_name = "Floor Patch";
            scale_str = (sp->flags & PATCH_FLAG_BIG_TEX) ? " [4x]" : " [1x]";
            tex_id = sp->tex_id;
        } else if (g_aim_target.sector_id >= 0) {
            const Sector *s = &map->sectors[g_aim_target.sector_id];
            hit_name = "Floor";
            scale_str = (s->flags & SECTOR_FLAG_BIG_FLOOR) ? " [4x]" : " [1x]";
            tex_id = s->floor_tex;
        }
    } else if (g_aim_target.type == AIM_HIT_CEILING) {
        if (g_aim_target.patch_idx >= 0 && g_aim_target.patch_idx < map->patch_count) {
            const SurfacePatch *sp = &map->patches[g_aim_target.patch_idx];
            hit_name = "Ceiling Patch";
            scale_str = (sp->flags & PATCH_FLAG_BIG_TEX) ? " [4x]" : " [1x]";
            tex_id = sp->tex_id;
        } else if (g_aim_target.sector_id >= 0) {
            const Sector *s = &map->sectors[g_aim_target.sector_id];
            hit_name = "Ceiling";
            scale_str = (s->flags & SECTOR_FLAG_BIG_CEILING) ? " [4x]" : " [1x]";
            tex_id = s->ceiling_tex;
        }
    } else if ((g_aim_target.type == AIM_HIT_PLATFORM_SIDE ||
                g_aim_target.type == AIM_HIT_PLATFORM_TOP ||
                g_aim_target.type == AIM_HIT_PLATFORM_BOTTOM) &&
               g_aim_target.plat_idx >= 0 && g_aim_target.plat_idx < map->platform_count) {
        const Platform *pl = &map->platforms[g_aim_target.plat_idx];
        scale_str = (pl->flags & PLAT_FLAG_BIG_TEX) ? " [4x]" : " [1x]";
        if (g_aim_target.type == AIM_HIT_PLATFORM_SIDE) {
            hit_name = "Platform Side";
            int32_t s = g_aim_target.wall_idx;
            if (s >= 0 && s < pl->vert_count) tex_id = pl->side_tex[s];
        } else if (g_aim_target.type == AIM_HIT_PLATFORM_TOP) {
            hit_name = "Platform Top";
            tex_id = pl->top_tex;
        } else {
            hit_name = "Platform Bottom";
            tex_id = pl->bottom_tex;
        }
    }
    int dropped = g_lights.dropped_lights + g_lights.dropped_paths +
                  g_lights.dropped_occluders + g_lights.dropped_sector_assignments;
    if (dropped > 0) snprintf(limits_buf, sizeof(limits_buf), " | Lighting limits: %d", dropped);
    snprintf(buf, sizeof(buf),
    "3D [TAB: 2D] | Aim: %s%s%s (Tex %d, Light %u) | Paint: Wheel/T/Y | F: Fit | [/]: Size | Q/E: Decal Z | -/+: Light | Ctrl+S%s",
    hit_name, hit_detail, scale_str, tex_id, light, limits_buf);
    SetWindowTextA(hwnd, buf);
    }
#endif // GAME_PAINT_H