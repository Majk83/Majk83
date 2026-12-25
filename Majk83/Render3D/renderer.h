#ifndef EDITOR_RENDERER_H
#define EDITOR_RENDERER_H

#include <stdint.h>
#include <math.h>
#include "config.h"
#include "types.h"
#include "draw2d.h"
#include "lights.h"

#ifndef VIEW_LAYER_ALL
#define VIEW_LAYER_ALL       0
#define VIEW_LAYER_FLOOR     1
#define VIEW_LAYER_CEILING   2
#define VIEW_LAYER_PLATFORMS 3
#define VIEW_LAYER_COUNT     4
#endif

#ifndef ENTITY_TYPE_DECAL
#define ENTITY_TYPE_DECAL 4
#endif

typedef struct {
    float cam_x;
    float cam_y;
    float cam_zoom;
    float grid_size;
    float hover_wx;
    float hover_wy;

    const Map *map;
    const Vec2 *draft_verts;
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
} EditorState;

static inline void er_world_to_screen(const EditorState *ed, float wx, float wy, int *sx, int *sy) {
    *sx = (int)roundf((wx - ed->cam_x) * ed->cam_zoom + (float)(WIDTH / 2));
    *sy = (int)roundf((wy - ed->cam_y) * ed->cam_zoom + (float)(HEIGHT / 2));
}

static inline void er_draw_ring(int cx, int cy, int rad, uint8_t r, uint8_t g, uint8_t b) {
    if (rad < 4 || rad > WIDTH) return;
    const int SEGS = 16;
    const float STEP = 6.2831853f / (float)SEGS;
    int px = cx + rad;
    int py = cy;
    for (int i = 1; i <= SEGS; i++) {
        float a = (float)i * STEP;
        int nx = cx + (int)roundf(cosf(a) * (float)rad);
        int ny = cy + (int)roundf(sinf(a) * (float)rad);
        draw_line(px, py, nx, ny, r, g, b);
        px = nx;
        py = ny;
    }
}

static void er_draw_grid(const EditorState *ed) {
    float step = (ed->grid_size > 0.05f) ? ed->grid_size : 1.0f;
    while (step * ed->cam_zoom < 10.0f) step *= 2.0f;

    float half_w = (float)(WIDTH / 2) / ed->cam_zoom;
    float half_h = (float)(HEIGHT / 2) / ed->cam_zoom;

    float min_x = floorf((ed->cam_x - half_w) / step) * step;
    float max_x = ceilf((ed->cam_x + half_w) / step) * step;
    float min_y = floorf((ed->cam_y - half_h) / step) * step;
    float max_y = ceilf((ed->cam_y + half_h) / step) * step;

    for (float wx = min_x; wx <= max_x; wx += step) {
        int sx, sy;
        er_world_to_screen(ed, wx, 0.0f, &sx, &sy);
        uint8_t c = (fabsf(wx) < 0.001f) ? 65 : 30;
        for (int y = 0; y < HEIGHT; y++) {
            draw_pixel(sx, y, c, c, (uint8_t)(c + 8));
        }
    }

    for (float wy = min_y; wy <= max_y; wy += step) {
        int sx, sy;
        er_world_to_screen(ed, 0.0f, wy, &sx, &sy);
        uint8_t c = (fabsf(wy) < 0.001f) ? 65 : 30;
        for (int x = 0; x < WIDTH; x++) {
            draw_pixel(x, sy, c, c, (uint8_t)(c + 8));
        }
    }
}

static void render_editor(const EditorState *ed) {
    if (!ed) return;

    for (int i = 0; i < WIDTH * HEIGHT; i++) {
        framebuffer[i].r = 18;
        framebuffer[i].g = 20;
        framebuffer[i].b = 26;
        framebuffer[i].a = 255;
    }

    er_draw_grid(ed);

    const Map *m = ed->map;
    if (m) {
        int show_sectors = (ed->view_layer != VIEW_LAYER_PLATFORMS);
        int show_floor   = (ed->view_layer == VIEW_LAYER_ALL || ed->view_layer == VIEW_LAYER_FLOOR);
        int show_ceil    = (ed->view_layer == VIEW_LAYER_ALL || ed->view_layer == VIEW_LAYER_CEILING);
        int show_plats   = (ed->view_layer == VIEW_LAYER_ALL || ed->view_layer == VIEW_LAYER_PLATFORMS);

        // 1. Sectors & Slope Direction Arrows
        for (int32_t s = 0; s < m->sector_count; s++) {
            const Sector *sec = &m->sectors[s];
            if (sec->edit_layer > ed->room_layer) continue;
            int is_lower = sec->edit_layer < ed->room_layer;
            if (!show_sectors && !is_lower) continue;
            int is_sel = !is_lower && (s == ed->selected_sector);

            float cx_w = 0.0f, cy_w = 0.0f;
            for (int32_t i = 0; i < sec->wall_count; i++) {
                int32_t wall_idx = sec->first_wall + i;
                const Wall *w = &m->walls[wall_idx];
                Vec2 a = m->vertices[w->v0];
                Vec2 b = m->vertices[w->v1];
                cx_w += a.x;
                cy_w += a.y;

                int x0, y0, x1, y1;
                er_world_to_screen(ed, a.x, a.y, &x0, &y0);
                er_world_to_screen(ed, b.x, b.y, &x1, &y1);

                if (is_lower) {
                    draw_line(x0, y0, x1, y1, 62, 66, 76);
                } else if (wall_idx == ed->selected_wall) {
                    draw_line(x0, y0, x1, y1, 255, 225, 90);
                } else if (w->next_sector >= 0) {
                    draw_line(x0, y0, x1, y1, 70, 210, 255);
                } else if (is_sel) {
                    draw_line(x0, y0, x1, y1, 110, 255, 140);
                } else {
                    draw_line(x0, y0, x1, y1, 210, 215, 225);
                }
                if (!is_lower) draw_rectangle(x0 - 2, y0 - 2, 5, 5, 240, 240, 250);
            }

            if (!is_lower && sec->wall_count > 0) {
                cx_w /= (float)sec->wall_count;
                cy_w /= (float)sec->wall_count;
                int sx0, sy0, sx1, sy1;
                er_world_to_screen(ed, cx_w, cy_w, &sx0, &sy0);

                if (show_floor && fabsf(sec->floor_slope) > 0.001f) {
                    float a = sec->floor_slope_angle;
                    er_world_to_screen(ed, cx_w + cosf(a) * 0.85f, cy_w + sinf(a) * 0.85f, &sx1, &sy1);
                    draw_line(sx0, sy0, sx1, sy1, 80, 240, 190);
                    draw_rectangle(sx1 - 2, sy1 - 2, 5, 5, 80, 240, 190);
                }
                if (show_ceil && fabsf(sec->ceiling_slope) > 0.001f) {
                    float a = sec->ceiling_slope_angle;
                    er_world_to_screen(ed, cx_w + cosf(a) * 0.85f, cy_w + sinf(a) * 0.85f, &sx1, &sy1);
                    draw_line(sx0, sy0, sx1, sy1, 210, 120, 255);
                    draw_rectangle(sx1 - 2, sy1 - 2, 5, 5, 210, 120, 255);
                }
            }
        }

        // 2. Floor & Ceiling Surface Patches
        for (int32_t i = 0; i < m->patch_count; i++) {
            const SurfacePatch *sp = &m->patches[i];
            if (sp->sector_id < 0 || sp->sector_id >= m->sector_count) continue;
            int is_lower = m->sectors[sp->sector_id].edit_layer < ed->room_layer;
            if (m->sectors[sp->sector_id].edit_layer > ed->room_layer) continue;
            if (sp->surface == PATCH_SURFACE_FLOOR && !show_floor) continue;
            if (sp->surface == PATCH_SURFACE_CEILING && !show_ceil) continue;

            int is_sel = !is_lower && (i == ed->selected_patch);
            uint8_t r = is_lower ? 62 : (is_sel ? 255 : (sp->surface == PATCH_SURFACE_FLOOR ? 60  : 195));
            uint8_t g = is_lower ? 66 : (is_sel ? 255 : (sp->surface == PATCH_SURFACE_FLOOR ? 230 : 105));
            uint8_t b = is_lower ? 76 : (is_sel ? 110 : (sp->surface == PATCH_SURFACE_FLOOR ? 185 : 255));

            for (int v = 0; v < sp->vert_count; v++) {
                Vec2 a = sp->verts[v];
                Vec2 bv = sp->verts[(v + 1) % sp->vert_count];
                int x0, y0, x1, y1;
                er_world_to_screen(ed, a.x, a.y, &x0, &y0);
                er_world_to_screen(ed, bv.x, bv.y, &x1, &y1);
                draw_line(x0, y0, x1, y1, r, g, b);
                if (!is_lower) draw_rectangle(x0 - 2, y0 - 2, 5, 5, r, g, b);
            }
        }

        // 3. 3D Platforms / Bridges
        if (show_plats) {
            for (int32_t p = 0; p < m->platform_count; p++) {
                const Platform *pl = &m->platforms[p];
                if (pl->sector_id < 0 || pl->sector_id >= m->sector_count) continue;
                int is_lower = m->sectors[pl->sector_id].edit_layer < ed->room_layer;
                if (m->sectors[pl->sector_id].edit_layer > ed->room_layer) continue;
                int is_sel = !is_lower && (p == ed->selected_platform);
                uint8_t r = is_lower ? 62 : (is_sel ? 255 : 235);
                uint8_t g = is_lower ? 66 : (is_sel ? 235 : 150);
                uint8_t b = is_lower ? 76 : (is_sel ? 80 : 45);

                for (int i = 0; i < pl->vert_count; i++) {
                    Vec2 a = pl->verts[i];
                    Vec2 b_v = pl->verts[(i + 1) % pl->vert_count];
                    int x0, y0, x1, y1;
                    er_world_to_screen(ed, a.x, a.y, &x0, &y0);
                    er_world_to_screen(ed, b_v.x, b_v.y, &x1, &y1);
                    draw_line(x0, y0, x1, y1, r, g, b);
                    if (!is_lower) draw_rectangle(x0 - 2, y0 - 2, 5, 5, r, g, b);
                }
            }
        }

        // 4. Entities (Player Start, Lights synced with g_light_presets, Decal Sprites)
        for (int32_t i = 0; i < m->entity_count; i++) {
            const Entity *e = &m->entities[i];
            if (e->sector_id < 0 || e->sector_id >= m->sector_count ||
                m->sectors[e->sector_id].edit_layer != ed->room_layer) continue;
            int ex, ey;
            er_world_to_screen(ed, e->x, e->y, &ex, &ey);

            if (e->type_id == ENTITY_TYPE_PLAYER_START) {
                draw_rectangle(ex - 4, ey - 4, 9, 9, 80, 255, 120);
                int dx = (int)roundf(cosf(e->angle) * 14.0f);
                int dy = (int)roundf(sinf(e->angle) * 14.0f);
                draw_line(ex, ey, ex + dx, ey + dy, 80, 255, 120);
            } else if (e->type_id == ENTITY_TYPE_LIGHT_STATIC || e->type_id == ENTITY_TYPE_LIGHT_FLICKER) {
                const LightPreset *lp = &g_light_presets[e->flags % LIGHT_STYLE_COUNT];
                float rad = (e->angle > 0.1f) ? e->angle : DEFAULT_LIGHT_RADIUS;
                int screen_rad = (int)roundf(rad * ed->cam_zoom);
                er_draw_ring(ex, ey, screen_rad,
                             (uint8_t)(lp->ui_r / 3), (uint8_t)(lp->ui_g / 3), (uint8_t)(lp->ui_b / 3));
                draw_rectangle(ex - 4, ey - 4, 9, 9, lp->ui_r, lp->ui_g, lp->ui_b);
                draw_rectangle(ex - 1, ey - 1, 3, 3, 255, 255, 255);
                if (e->type_id == ENTITY_TYPE_LIGHT_FLICKER) {
                    draw_line(ex - 6, ey - 6, ex + 6, ey + 6, lp->ui_r, lp->ui_g, lp->ui_b);
                    draw_line(ex - 6, ey + 6, ex + 6, ey - 6, lp->ui_r, lp->ui_g, lp->ui_b);
                }
            } else if (e->type_id == ENTITY_TYPE_DECAL) {
                draw_rectangle(ex - 4, ey - 4, 9, 9, 255, 110, 220);
                draw_line(ex - 6, ey, ex + 6, ey, 255, 160, 240);
                draw_line(ex, ey - 6, ex, ey + 6, 255, 160, 240);
            }
        }
    }

    // 5. Active Draft Polygon
    if (ed->draft_verts && ed->draft_count > 0) {
        uint8_t dr = 120, dg = 255, db = 140;
        if (ed->platform_draw_mode) { dr = 255; dg = 180; db = 60; }
        else if (ed->patch_draw_mode == 1) { dr = 60;  dg = 235; db = 190; }
        else if (ed->patch_draw_mode == 2) { dr = 200; dg = 110; db = 255; }

        for (int i = 0; i < ed->draft_count; i++) {
            int x0, y0;
            er_world_to_screen(ed, ed->draft_verts[i].x, ed->draft_verts[i].y, &x0, &y0);
            draw_rectangle(x0 - 3, y0 - 3, 7, 7, dr, dg, db);
            if (i + 1 < ed->draft_count) {
                int x1, y1;
                er_world_to_screen(ed, ed->draft_verts[i + 1].x, ed->draft_verts[i + 1].y, &x1, &y1);
                draw_line(x0, y0, x1, y1, dr, dg, db);
            }
        }
        int lx, ly, hx, hy;
        er_world_to_screen(ed, ed->draft_verts[ed->draft_count - 1].x, ed->draft_verts[ed->draft_count - 1].y, &lx, &ly);
        er_world_to_screen(ed, ed->hover_wx, ed->hover_wy, &hx, &hy);
        draw_line(lx, ly, hx, hy, dr, dg, db);
    }

    if (ed->portal_draw_mode && ed->has_portal_start) {
        int px0, py0, hx, hy;
        er_world_to_screen(ed, ed->portal_p0.x, ed->portal_p0.y, &px0, &py0);
        er_world_to_screen(ed, ed->hover_wx, ed->hover_wy, &hx, &hy);
        draw_rectangle(px0 - 3, py0 - 3, 7, 7, 70, 210, 255);
        draw_line(px0, py0, hx, hy, 70, 210, 255);
    }

    // 6. Snapped Cursor Crosshair
    int cx, cy;
    er_world_to_screen(ed, ed->hover_wx, ed->hover_wy, &cx, &cy);
    draw_line(cx - 6, cy, cx + 6, cy, 255, 255, 255);
    draw_line(cx, cy - 6, cx, cy + 6, 255, 255, 255);
}

#endif // EDITOR_RENDERER_H


