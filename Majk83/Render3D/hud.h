#ifndef EDITOR_HUD_H
#define EDITOR_HUD_H

#include <windows.h>
#include <stdio.h>
#include <math.h>
#include "config.h"
#include "types.h"
#include "draw2d.h"
#include "renderer.h"
#include "lights.h"

#define HUD_PANEL_H 94

static void hud_draw_background(void) {
    for (int y = 0; HUD_PANEL_H > y; y++) {
        for (int x = 0; WIDTH > x; x++) {
            draw_pixel(x, y, 16, 18, 24);
        }
    }
    for (int x = 0; WIDTH > x; x++) {
        draw_pixel(x, HUD_PANEL_H, 60, 70, 90);
    }
}

static inline int32_t hud_find_entity_near(const Map *m, float wx, float wy, float rad, int is_light, int32_t room_layer) {
    if (!m) return -1;
    int32_t best = -1;
    float best_d2 = rad * rad;
    for (int32_t i = m->entity_count - 1; i >= 0; i--) {
        const Entity *e = &m->entities[i];
        if (e->sector_id < 0 || e->sector_id >= m->sector_count ||
            m->sectors[e->sector_id].edit_layer != room_layer) continue;
        int match = is_light
                  ? (e->type_id == ENTITY_TYPE_LIGHT_STATIC || e->type_id == ENTITY_TYPE_LIGHT_FLICKER)
                  : (e->type_id == ENTITY_TYPE_DECAL);
        if (match) {
            float dx = e->x - wx, dy = e->y - wy;
            float d2 = dx * dx + dy * dy;
            if (best_d2 >= d2) {
                best_d2 = d2;
                best = i;
            }
        }
    }
    return best;
}

static void hud_draw_text(HDC hdc, int win_w, int win_h, const EditorState *ed) {
    if (!hdc || !ed || !ed->map || 0 >= win_w || 0 >= win_h) return;

    SetBkMode(hdc, TRANSPARENT);
    HFONT font = CreateFontA(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    HFONT old_font = (HFONT)SelectObject(hdc, font);

    const Map *m = ed->map;

    static const char *layer_names[VIEW_LAYER_COUNT] = {
        "0: ALL LAYERS",
        "1: FLOOR LAYER",
        "2: CEILING LAYER",
        "3: PLATFORMS LAYER"
    };
    const char *layer_str = (ed->view_layer >= 0 && VIEW_LAYER_COUNT > ed->view_layer)
                          ? layer_names[ed->view_layer] : "0: ALL LAYERS";

    const char *mode_str = "DRAW SECTOR";
    COLORREF mode_col = RGB(120, 255, 140);
    if (ed->portal_draw_mode) {
        mode_str = "DRAW PORTAL";
        mode_col = RGB(70, 210, 255);
    } else if (ed->platform_draw_mode) {
        mode_str = "DRAW 3D PLATFORM";
        mode_col = RGB(255, 190, 70);
    } else if (ed->patch_draw_mode == 1) {
        mode_str = "DRAW FLOOR PATCH";
        mode_col = RGB(70, 240, 195);
    } else if (ed->patch_draw_mode == 2) {
        mode_str = "DRAW CEILING PATCH";
        mode_col = RGB(210, 120, 255);
    }

    char line1[256];
    snprintf(line1, sizeof(line1),
             "Room %d (Z %.1f) [Ctrl+[/]] | View: %s | %s | Cursor: (%.1f, %.1f)",
             ed->room_layer, (float)ed->room_layer * ROOM_LAYER_HEIGHT, layer_str, mode_str,
             ed->hover_wx, ed->hover_wy);
    SetTextColor(hdc, mode_col);
    TextOutA(hdc, 12, 8, line1, (int)strlen(line1));

    char line2[256];
    int32_t hov_decal = hud_find_entity_near(m, ed->hover_wx, ed->hover_wy, 0.75f, 0, ed->room_layer);
    int32_t hov_light = (0 > hov_decal) ? hud_find_entity_near(m, ed->hover_wx, ed->hover_wy, 0.75f, 1, ed->room_layer) : -1;

    if (hov_decal >= 0) {
        const Entity *d = &m->entities[hov_decal];
        float sc = (d->angle > 0.05f) ? d->angle : 1.0f;
        snprintf(line2, sizeof(line2),
                 "Decal #%d (Sector %d) | Tex: %u [K/T/Y] | Size: %.2fx [[/]] | Z: %.2f [Q/A] | Del: Remove",
                 hov_decal, d->sector_id, d->tag, sc, d->z);
        SetTextColor(hdc, RGB(255, 145, 235));
    } else if (hov_light >= 0) {
        const Entity *l = &m->entities[hov_light];
        const LightPreset *lp = &g_light_presets[l->flags % LIGHT_STYLE_COUNT];
        float rad = (l->angle > 0.1f) ? l->angle : DEFAULT_LIGHT_RADIUS;
        uint16_t pwr = (l->tag > 0) ? l->tag : 135;
        snprintf(line2, sizeof(line2),
                 "%s Light #%d | Color: %s [C] | Radius: %.1f [[/]] | Power: %u%% [V] | O: Toggle/Del",
                 (l->type_id == ENTITY_TYPE_LIGHT_FLICKER) ? "Flicker" : "Static",
                 hov_light, lp->name, rad, pwr);
        SetTextColor(hdc, RGB(lp->ui_r, lp->ui_g, lp->ui_b));
    } else if (ed->selected_wall >= 0 && ed->selected_wall < m->wall_count) {
        const Wall *wall = &m->walls[ed->selected_wall];
        const char *band_name = (ed->wall_tex_band == 1) ? "Upper" :
                                (ed->wall_tex_band == 2) ? "Lower" : "Middle";
        int32_t tex_id = (ed->wall_tex_band == 1) ? wall->upper_tex :
                         (ed->wall_tex_band == 2) ? wall->lower_tex : wall->middle_tex;
        snprintf(line2, sizeof(line2), "Wall #%d | %s texture: %d [T/Y] | G: Change wall band",
                 ed->selected_wall, band_name, tex_id);
        SetTextColor(hdc, RGB(255, 225, 90));
    } else if (ed->selected_patch >= 0 && m->patch_count > ed->selected_patch) {
        const SurfacePatch *sp = &m->patches[ed->selected_patch];
        snprintf(line2, sizeof(line2),
                 "Selected %s Patch #%d (Sector %d) | Tex: %d [T/Y: Cycle Tex, Del: Delete]",
                 (sp->surface == PATCH_SURFACE_CEILING) ? "CEILING" : "FLOOR",
                 ed->selected_patch, sp->sector_id, sp->tex_id);
        SetTextColor(hdc, RGB(120, 245, 215));
    } else if (ed->selected_platform >= 0 && m->platform_count > ed->selected_platform) {
        const Platform *pl = &m->platforms[ed->selected_platform];
        snprintf(line2, sizeof(line2),
                 "Selected 3D Platform #%d (Sector %d) | Bottom Z: %.2f [Q/A] | Top Z: %.2f [W/S] | Del: Delete",
                 ed->selected_platform, pl->sector_id, pl->bottom_z, pl->top_z);
        SetTextColor(hdc, RGB(255, 225, 100));
    } else if (ed->selected_sector >= 0 && m->sector_count > ed->selected_sector) {
        const Sector *sec = &m->sectors[ed->selected_sector];
        int sky = (sec->flags & SECTOR_FLAG_NO_CEILING) != 0;
        int f_deg = (int)roundf(sec->floor_slope_angle * 57.29578f) % 360;
        int c_deg = (int)roundf(sec->ceiling_slope_angle * 57.29578f) % 360;
        snprintf(line2, sizeof(line2),
                 "Sector #%d | Flr:%.2f Ceil:%.2f%s | FlrSlope:%.2f@%d deg CeilSlope:%.2f@%d deg | Light:%u",
                 ed->selected_sector, sec->floor_z, sec->ceiling_z, sky ? " [SKY]" : "",
                 sec->floor_slope, f_deg, sec->ceiling_slope, c_deg, sec->light_level);
        SetTextColor(hdc, RGB(140, 255, 160));
    } else {
        snprintf(line2, sizeof(line2),
                 "Selection: None (Hold SHIFT + Left-Click inside a Sector, Patch, or 3D Platform)");
        SetTextColor(hdc, RGB(180, 190, 205));
    }
    TextOutA(hdc, 12, 29, line2, (int)strlen(line2));

    const char *line3 = "Shift+LMB near wall: Select side | T/Y: Texture | G: Wall band | Draw: LMB Sector | B Platform | U Patch | M Portal | O Light | K Decal | P Spawn";
    SetTextColor(hdc, RGB(165, 180, 205));
    TextOutA(hdc, 12, 50, line3, (int)strlen(line3));

    const char *line4 = "Room: Ctrl+[ / Ctrl+] | View: L/1-4 | Edit: Q/A FlrZ, W/S CeilZ, R/T Slope | TAB 3D | Ctrl+S Save";
    SetTextColor(hdc, RGB(145, 160, 185));
    TextOutA(hdc, 12, 70, line4, (int)strlen(line4));

    SelectObject(hdc, old_font);
    DeleteObject(font);
}

#endif // EDITOR_HUD_H
