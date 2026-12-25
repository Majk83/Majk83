#ifndef EDITOR_INPUT_HELPERS_H
#define EDITOR_INPUT_HELPERS_H

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "config.h"
#include "types.h"
#include "map.h"
#include "lights.h"
#include "player.h"

#ifndef PI
#define PI 3.14159265358979323846f
#endif

#ifndef ENTITY_TYPE_DECAL
#define ENTITY_TYPE_DECAL 4
#endif

#ifndef VIEW_LAYER_ALL
#define VIEW_LAYER_ALL       0
#define VIEW_LAYER_FLOOR     1
#define VIEW_LAYER_CEILING   2
#define VIEW_LAYER_PLATFORMS 3
#define VIEW_LAYER_COUNT     4
#endif

typedef struct {
    float cam_x;
    float cam_y;
    float cam_zoom;
    float grid_size;
    float hover_wx;
    float hover_wy;
    float raw_wx;
    float raw_wy;

    int is_panning;
    int pan_start_sx;
    int pan_start_sy;
    float pan_start_cam_x;
    float pan_start_cam_y;

    Map map;
    Vec2 *draft_verts;
    int draft_count;

    int32_t selected_sector;
    int32_t selected_platform;
    int32_t selected_patch;
    int32_t selected_wall;
    int wall_tex_band;
    int portal_draw_mode;
    int platform_draw_mode;
    int patch_draw_mode; // 0 = off, 1 = floor patch, 2 = ceiling patch
    int has_portal_start;
    Vec2 portal_p0;
    int view_layer;
    int32_t room_layer;
} EditorContext;

static void commit_sector(Map *m, Vec2 *pts, int count, int32_t room_layer);
static void editor_create_portal_between(Map *m, Vec2 p0, Vec2 p1, int32_t room_layer);
static void ensure_clockwise(Vec2 *pts, int count);

static inline float input_snap_to_grid(float val, float grid) {
    return roundf(val / grid) * grid;
}

static inline void input_screen_to_world(const EditorContext *ed, int sx, int sy, float *wx, float *wy) {
    *wx = ed->cam_x + (float)(sx - WIDTH / 2) / ed->cam_zoom;
    *wy = ed->cam_y + (float)(sy - HEIGHT / 2) / ed->cam_zoom;
}

static inline int input_point_in_poly(const Vec2 *verts, int count, float px, float py) {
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

static inline void input_cycle_selected_wall_texture(EditorContext *ed, int delta, int32_t texture_count) {
    if (!ed || texture_count <= 0 ||
        ed->selected_wall < 0 || ed->selected_wall >= ed->map.wall_count) return;

    Wall *wall = &ed->map.walls[ed->selected_wall];
    int32_t *texture = NULL;
    if (ed->wall_tex_band == 0) texture = &wall->middle_tex;
    else if (ed->wall_tex_band == 1) texture = &wall->upper_tex;
    else if (ed->wall_tex_band == 2) texture = &wall->lower_tex;
    if (!texture) return;

    int32_t tex_id = *texture % texture_count;
    if (tex_id < 0) tex_id += texture_count;
    *texture = (tex_id + delta + texture_count) % texture_count;
}

static inline int input_sector_is_layer(const Map *m, int32_t sector_id, int32_t room_layer) {
    return m && sector_id >= 0 && sector_id < m->sector_count &&
           m->sectors[sector_id].edit_layer == room_layer;
}

static inline int32_t input_lowest_room_layer(const Map *m) {
    if (!m || m->sector_count <= 0) return 0;
    int32_t layer = m->sectors[0].edit_layer;
    for (int32_t i = 1; i < m->sector_count; i++) {
        if (m->sectors[i].edit_layer < layer) layer = m->sectors[i].edit_layer;
    }
    return layer;
}

static inline int32_t input_first_sector_on_layer(const Map *m, int32_t room_layer) {
    if (!m) return -1;
    for (int32_t i = 0; i < m->sector_count; i++) {
        if (m->sectors[i].edit_layer == room_layer) return i;
    }
    return -1;
}

static inline int32_t input_find_sector_at(const Map *m, float wx, float wy, int32_t room_layer) {
    if (!m) return -1;
    for (int32_t s = m->sector_count - 1; s >= 0; s--) {
        const Sector *sec = m->sectors + s;
        if (sec->edit_layer != room_layer) continue;
        int inside = 0;
        for (int32_t i = 0; i < sec->wall_count; i++) {
            const Wall *w = m->walls + (sec->first_wall + i);
            Vec2 a = m->vertices[w->v0];
            Vec2 b = m->vertices[w->v1];
            if (((a.y > wy) != (b.y > wy)) &&
                (wx < (b.x - a.x) * (wy - a.y) / (b.y - a.y + 1e-6f) + a.x)) {
                inside = !inside;
            }
        }
        if (inside) return s;
    }
    return -1;
}

static inline int32_t input_find_wall_near(
    const Map *m, float wx, float wy, float radius, int32_t room_layer
) {
    if (!m || radius < 0.0f) return -1;
    int32_t point_sector = input_find_sector_at(m, wx, wy, room_layer);
    float max_dist_sq = radius * radius;
    float nearest_dist_sq = max_dist_sq;
    int32_t nearest_wall = -1;
    int nearest_is_point_sector = 0;

    for (int32_t s = 0; s < m->sector_count; s++) {
        const Sector *sec = &m->sectors[s];
        if (sec->edit_layer != room_layer) continue;
        for (int32_t i = 0; i < sec->wall_count; i++) {
            int32_t wall_idx = sec->first_wall + i;
            const Wall *wall = &m->walls[wall_idx];
            Vec2 a = m->vertices[wall->v0];
            Vec2 b = m->vertices[wall->v1];
            float dx = b.x - a.x;
            float dy = b.y - a.y;
            float length_sq = dx * dx + dy * dy;
            if (length_sq <= 1e-6f) continue;

            float t = ((wx - a.x) * dx + (wy - a.y) * dy) / length_sq;
            if (t < 0.0f) t = 0.0f;
            else if (t > 1.0f) t = 1.0f;
            float px = a.x + t * dx;
            float py = a.y + t * dy;
            float dist_x = wx - px;
            float dist_y = wy - py;
            float dist_sq = dist_x * dist_x + dist_y * dist_y;
            int is_point_sector = (s == point_sector);
            if (dist_sq > max_dist_sq) continue;
            if (nearest_wall < 0 || dist_sq < nearest_dist_sq - 1e-6f ||
                (fabsf(dist_sq - nearest_dist_sq) <= 1e-6f &&
                 is_point_sector && !nearest_is_point_sector)) {
                nearest_dist_sq = dist_sq;
                nearest_wall = wall_idx;
                nearest_is_point_sector = is_point_sector;
            }
        }
    }
    return nearest_wall;
}

static inline int32_t input_find_platform_at(const Map *m, float wx, float wy, int32_t room_layer) {
    if (!m) return -1;
    for (int32_t p = m->platform_count - 1; p >= 0; p--) {
        if (!input_sector_is_layer(m, m->platforms[p].sector_id, room_layer)) continue;
        if (input_point_in_poly(m->platforms[p].verts, m->platforms[p].vert_count, wx, wy)) return p;
    }
    return -1;
}

static inline int32_t input_find_patch_at(const Map *m, float wx, float wy, int surface_filter, int32_t room_layer) {
    if (!m) return -1;
    for (int32_t i = m->patch_count - 1; i >= 0; i--) {
        const SurfacePatch *sp = &m->patches[i];
        if (!input_sector_is_layer(m, sp->sector_id, room_layer)) continue;
        if (surface_filter >= 0 && sp->surface != surface_filter) continue;
        if (input_point_in_poly(sp->verts, sp->vert_count, wx, wy)) return i;
    }
    return -1;
}

static inline int32_t input_find_light_near(const Map *m, float wx, float wy, float radius, int32_t room_layer) {
    if (!m) return -1;
    float r2 = radius * radius;
    for (int32_t i = m->entity_count - 1; i >= 0; i--) {
        const Entity *e = &m->entities[i];
        if ((e->type_id == ENTITY_TYPE_LIGHT_STATIC || e->type_id == ENTITY_TYPE_LIGHT_FLICKER) &&
            input_sector_is_layer(m, e->sector_id, room_layer)) {
            float dx = e->x - wx, dy = e->y - wy;
            if (dx * dx + dy * dy <= r2) return i;
        }
    }
    return -1;
}

static inline int32_t input_find_decal_near(const Map *m, float wx, float wy, float radius, int32_t room_layer) {
    if (!m) return -1;
    float r2 = radius * radius;
    for (int32_t i = m->entity_count - 1; i >= 0; i--) {
        const Entity *e = &m->entities[i];
        if (e->type_id == ENTITY_TYPE_DECAL && input_sector_is_layer(m, e->sector_id, room_layer)) {
            float dx = e->x - wx, dy = e->y - wy;
            if (dx * dx + dy * dy <= r2) return i;
        }
    }
    return -1;
}

static inline void input_commit_platform(EditorContext *ed) {
    if (!ed || ed->draft_count < 3 || ed->draft_count > MAX_PLATFORM_VERTS) return;

    float cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < ed->draft_count; i++) {
        cx += ed->draft_verts[i].x;
        cy += ed->draft_verts[i].y;
    }
    cx /= (float)ed->draft_count;
    cy /= (float)ed->draft_count;

    int32_t sec_id = input_find_sector_at(&ed->map, cx, cy, ed->room_layer);
    if (sec_id < 0) return;

    Platform *tmp = (Platform *)realloc(ed->map.platforms, (size_t)(ed->map.platform_count + 1) * sizeof(Platform));
    if (!tmp) return;
    ed->map.platforms = tmp;

    int32_t p_idx = ed->map.platform_count++;
    Platform *pl = &ed->map.platforms[p_idx];
    memset(pl, 0, sizeof(Platform));
    pl->sector_id = sec_id;
    pl->vert_count = ed->draft_count;
    for (int i = 0; i < ed->draft_count; i++) pl->verts[i] = ed->draft_verts[i];
    ensure_clockwise(pl->verts, pl->vert_count);

    pl->bottom_z = player_eval_floor_z(&ed->map, sec_id, cx, cy);
    pl->top_z = pl->bottom_z + 1.0f;
    for (int i = 0; i < MAX_PLATFORM_VERTS; i++) pl->side_tex[i] = 3;
    pl->top_tex = 1;
    pl->bottom_tex = 2;

    ed->selected_platform = p_idx;
    ed->selected_sector = -1;
    ed->selected_patch = -1;
}

static inline void input_commit_patch(EditorContext *ed) {
    if (!ed || ed->draft_count < 3 || ed->draft_count > MAX_PATCH_VERTS) return;

    float cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < ed->draft_count; i++) {
        cx += ed->draft_verts[i].x;
        cy += ed->draft_verts[i].y;
    }
    cx /= (float)ed->draft_count;
    cy /= (float)ed->draft_count;

    int32_t sec_id = input_find_sector_at(&ed->map, cx, cy, ed->room_layer);
    if (sec_id < 0) return;

    SurfacePatch *tmp = (SurfacePatch *)realloc(ed->map.patches, (size_t)(ed->map.patch_count + 1) * sizeof(SurfacePatch));
    if (!tmp) return;
    ed->map.patches = tmp;

    int32_t idx = ed->map.patch_count++;
    SurfacePatch *sp = &ed->map.patches[idx];
    memset(sp, 0, sizeof(SurfacePatch));
    sp->sector_id = sec_id;
    sp->surface = (ed->patch_draw_mode == 2) ? PATCH_SURFACE_CEILING : PATCH_SURFACE_FLOOR;
    sp->tex_id = (sp->surface == PATCH_SURFACE_CEILING) ? 2 : 3;
    sp->vert_count = ed->draft_count;
    for (int i = 0; i < ed->draft_count; i++) sp->verts[i] = ed->draft_verts[i];
    ensure_clockwise(sp->verts, sp->vert_count);

    ed->selected_patch = idx;
    ed->selected_sector = -1;
    ed->selected_platform = -1;
}

static inline void input_delete_platform(EditorContext *ed, int32_t idx) {
    if (!ed || idx < 0 || idx >= ed->map.platform_count) return;
    memmove(ed->map.platforms + idx, ed->map.platforms + idx + 1,
            (size_t)(ed->map.platform_count - (idx + 1)) * sizeof(Platform));
    ed->map.platform_count--;
    ed->selected_platform = -1;
}

static inline void input_delete_patch(EditorContext *ed, int32_t idx) {
    if (!ed || idx < 0 || idx >= ed->map.patch_count) return;
    memmove(ed->map.patches + idx, ed->map.patches + idx + 1,
            (size_t)(ed->map.patch_count - (idx + 1)) * sizeof(SurfacePatch));
    ed->map.patch_count--;
    ed->selected_patch = -1;
}

static inline void input_delete_sector(EditorContext *ed, int32_t del_s) {
    if (!ed || del_s < 0 || del_s >= ed->map.sector_count) return;
    Map *m = &ed->map;
    int32_t first_w = m->sectors[del_s].first_wall;
    int32_t rem_w   = m->sectors[del_s].wall_count;

    for (int32_t i = 0; i < m->portal_count; ) {
        Portal *p = &m->portals[i];
        if (p->sector_a == del_s || p->sector_b == del_s) {
            memmove(m->portals + i, m->portals + i + 1, (size_t)(m->portal_count - (i + 1)) * sizeof(Portal));
            m->portal_count--;
        } else {
            if (p->sector_a > del_s) p->sector_a--;
            if (p->sector_b > del_s) p->sector_b--;
            if (p->wall_a >= first_w + rem_w) p->wall_a -= rem_w;
            if (p->wall_b >= first_w + rem_w) p->wall_b -= rem_w;
            i++;
        }
    }

    if (rem_w > 0 && first_w + rem_w <= m->wall_count) {
        memmove(m->walls + first_w, m->walls + first_w + rem_w, (size_t)(m->wall_count - (first_w + rem_w)) * sizeof(Wall));
        m->wall_count -= rem_w;
    }
    for (int32_t i = 0; i < m->wall_count; i++) {
        if (m->walls[i].next_sector == del_s) { m->walls[i].next_sector = -1; m->walls[i].next_wall = -1; }
        else {
            if (m->walls[i].next_sector > del_s) m->walls[i].next_sector--;
            if (m->walls[i].next_wall >= first_w + rem_w) m->walls[i].next_wall -= rem_w;
        }
    }

    for (int32_t i = 0; i < m->platform_count; ) {
        if (m->platforms[i].sector_id == del_s) {
            memmove(m->platforms + i, m->platforms + i + 1, (size_t)(m->platform_count - (i + 1)) * sizeof(Platform));
            m->platform_count--;
        } else {
            if (m->platforms[i].sector_id > del_s) m->platforms[i].sector_id--;
            i++;
        }
    }

    for (int32_t i = 0; i < m->patch_count; ) {
        if (m->patches[i].sector_id == del_s) {
            memmove(m->patches + i, m->patches + i + 1, (size_t)(m->patch_count - (i + 1)) * sizeof(SurfacePatch));
            m->patch_count--;
        } else {
            if (m->patches[i].sector_id > del_s) m->patches[i].sector_id--;
            i++;
        }
    }

    for (int32_t i = 0; i < m->entity_count; i++) {
        if (m->entities[i].sector_id == del_s) m->entities[i].sector_id = -1;
        else if (m->entities[i].sector_id > del_s) m->entities[i].sector_id--;
    }

    for (int32_t s = del_s + 1; s < m->sector_count; s++) m->sectors[s].first_wall -= rem_w;
    memmove(m->sectors + del_s, m->sectors + del_s + 1, (size_t)(m->sector_count - (del_s + 1)) * sizeof(Sector));
    m->sector_count--;

    ed->selected_sector = -1;
    ed->selected_platform = -1;
    ed->selected_patch = -1;
    map_bind_portals(m);
}

static inline void input_place_or_rotate_player_start(EditorContext *ed, float wx, float wy) {
    if (!ed) return;
    int32_t sec_id = input_find_sector_at(&ed->map, wx, wy, ed->room_layer);
    if (sec_id < 0) return;

    float floor_z = player_eval_floor_z(&ed->map, sec_id, wx, wy);
    for (int32_t i = 0; i < ed->map.entity_count; i++) {
        Entity *e = &ed->map.entities[i];
        if (e->type_id == ENTITY_TYPE_PLAYER_START) {
            if (fabsf(e->x - wx) < 0.05f && fabsf(e->y - wy) < 0.05f) {
                e->angle += PI * 0.25f;
                if (e->angle >= 2.0f * PI) e->angle -= 2.0f * PI;
            } else {
                e->x = wx; e->y = wy; e->z = floor_z; e->sector_id = sec_id;
            }
            return;
        }
    }

    Entity *tmp = (Entity *)realloc(ed->map.entities, (size_t)(ed->map.entity_count + 1) * sizeof(Entity));
    if (!tmp) return;
    ed->map.entities = tmp;

    Entity *e = &ed->map.entities[ed->map.entity_count++];
    memset(e, 0, sizeof(Entity));
    e->x = wx; e->y = wy; e->z = floor_z;
    e->sector_id = sec_id;
    e->type_id = ENTITY_TYPE_PLAYER_START;
}

static inline void input_toggle_or_place_light(EditorContext *ed, float wx, float wy) {
    if (!ed) return;
    int32_t existing = input_find_light_near(&ed->map, wx, wy, 0.55f, ed->room_layer);
    if (existing >= 0) {
        Entity *e = &ed->map.entities[existing];
        if (e->type_id == ENTITY_TYPE_LIGHT_STATIC) {
            e->type_id = ENTITY_TYPE_LIGHT_FLICKER;
        } else {
            memmove(ed->map.entities + existing, ed->map.entities + existing + 1,
                    (size_t)(ed->map.entity_count - (existing + 1)) * sizeof(Entity));
            ed->map.entity_count--;
        }
        return;
    }

    int32_t sec_id = input_find_sector_at(&ed->map, wx, wy, ed->room_layer);
    if (sec_id < 0) return;

    Entity *tmp = (Entity *)realloc(ed->map.entities, (size_t)(ed->map.entity_count + 1) * sizeof(Entity));
    if (!tmp) return;
    ed->map.entities = tmp;

    Entity *e = &ed->map.entities[ed->map.entity_count++];
    memset(e, 0, sizeof(Entity));
    e->x = wx;
    e->y = wy;
    e->z = player_eval_floor_z(&ed->map, sec_id, wx, wy) + 1.5f;
    e->angle = DEFAULT_LIGHT_RADIUS;
    e->sector_id = sec_id;
    e->type_id = ENTITY_TYPE_LIGHT_STATIC;
    e->tag = 135;
}

static inline void input_place_or_cycle_decal(EditorContext *ed, float wx, float wy) {
    if (!ed) return;
    int32_t existing = input_find_decal_near(&ed->map, wx, wy, 0.5f, ed->room_layer);
    if (existing >= 0) {
        ed->map.entities[existing].tag = (uint16_t)((ed->map.entities[existing].tag + 1) % 32);
        return;
    }

    int32_t sec_id = input_find_sector_at(&ed->map, wx, wy, ed->room_layer);
    if (sec_id < 0) return;

    float base_z = player_eval_floor_z(&ed->map, sec_id, wx, wy);
    for (int32_t p = 0; p < ed->map.platform_count; p++) {
        const Platform *pl = &ed->map.platforms[p];
        if (pl->sector_id == sec_id && pl->top_z > base_z &&
            input_point_in_poly(pl->verts, pl->vert_count, wx, wy)) {
            base_z = pl->top_z;
        }
    }

    Entity *tmp = (Entity *)realloc(ed->map.entities, (size_t)(ed->map.entity_count + 1) * sizeof(Entity));
    if (!tmp) return;
    ed->map.entities = tmp;

    Entity *e = &ed->map.entities[ed->map.entity_count++];
    memset(e, 0, sizeof(Entity));
    e->x = wx;
    e->y = wy;
    e->z = base_z;
    e->angle = 1.0f;
    e->sector_id = sec_id;
    e->type_id = ENTITY_TYPE_DECAL;
}

#endif // EDITOR_INPUT_HELPERS_H


