#ifndef INPUT_H
#define INPUT_H

#include "editor_input_helpers.h"

static void input_on_lbuttondown(HWND hwnd, EditorContext *ed, int sx, int sy) {
    if (!ed) return;
    RECT rc;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    int vx = (sx * WIDTH) / rc.right;
    int vy = (sy * HEIGHT) / rc.bottom;

    float raw_wx, raw_wy;
    input_screen_to_world(ed, vx, vy, &raw_wx, &raw_wy);
    ed->raw_wx = raw_wx;
    ed->raw_wy = raw_wy;
    float wx = input_snap_to_grid(raw_wx, ed->grid_size);
    float wy = input_snap_to_grid(raw_wy, ed->grid_size);

    int shift_down = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

    // Layer-aware Shift+Click selection
    if (shift_down && ed->draft_count == 0 && !ed->portal_draw_mode && !ed->platform_draw_mode && !ed->patch_draw_mode) {
        if (ed->view_layer != VIEW_LAYER_PLATFORMS) {
            int32_t hit_wall = input_find_wall_near(
                &ed->map, raw_wx, raw_wy, 6.0f / ed->cam_zoom, ed->room_layer);
            if (hit_wall >= 0) {
                ed->selected_wall = hit_wall;
                ed->wall_tex_band = 0;
                ed->selected_sector = -1;
                ed->selected_platform = -1;
                ed->selected_patch = -1;
                InvalidateRect(hwnd, NULL, FALSE);
                return;
            }
        }
        ed->selected_wall = -1;
        if (ed->view_layer == VIEW_LAYER_PLATFORMS) {
            int32_t hit_plat = input_find_platform_at(&ed->map, raw_wx, raw_wy, ed->room_layer);
            if (hit_plat >= 0) {
                ed->selected_platform = hit_plat;
                ed->selected_sector = -1;
                ed->selected_patch = -1;
            }
        } else if (ed->view_layer == VIEW_LAYER_FLOOR) {
            int32_t hit_patch = input_find_patch_at(&ed->map, raw_wx, raw_wy, PATCH_SURFACE_FLOOR, ed->room_layer);
            if (hit_patch >= 0) {
                ed->selected_patch = hit_patch;
                ed->selected_sector = -1;
                ed->selected_platform = -1;
            } else {
                int32_t hit_sec = input_find_sector_at(&ed->map, raw_wx, raw_wy, ed->room_layer);
                if (hit_sec >= 0) { ed->selected_sector = hit_sec; ed->selected_patch = -1; ed->selected_platform = -1; }
            }
        } else if (ed->view_layer == VIEW_LAYER_CEILING) {
            int32_t hit_patch = input_find_patch_at(&ed->map, raw_wx, raw_wy, PATCH_SURFACE_CEILING, ed->room_layer);
            if (hit_patch >= 0) {
                ed->selected_patch = hit_patch;
                ed->selected_sector = -1;
                ed->selected_platform = -1;
            } else {
                int32_t hit_sec = input_find_sector_at(&ed->map, raw_wx, raw_wy, ed->room_layer);
                if (hit_sec >= 0) { ed->selected_sector = hit_sec; ed->selected_patch = -1; ed->selected_platform = -1; }
            }
        } else {
            int32_t hit_plat = input_find_platform_at(&ed->map, raw_wx, raw_wy, ed->room_layer);
            int32_t hit_patch = (hit_plat < 0) ? input_find_patch_at(&ed->map, raw_wx, raw_wy, -1, ed->room_layer) : -1;
            if (hit_plat >= 0) {
                ed->selected_platform = hit_plat; ed->selected_sector = -1; ed->selected_patch = -1;
            } else if (hit_patch >= 0) {
                ed->selected_patch = hit_patch; ed->selected_sector = -1; ed->selected_platform = -1;
            } else {
                int32_t hit_sec = input_find_sector_at(&ed->map, raw_wx, raw_wy, ed->room_layer);
                if (hit_sec >= 0) { ed->selected_sector = hit_sec; ed->selected_platform = -1; ed->selected_patch = -1; }
            }
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (ed->portal_draw_mode) {
        if (!ed->has_portal_start) {
            ed->portal_p0 = (Vec2){wx, wy};
            ed->has_portal_start = 1;
        } else {
            editor_create_portal_between(&ed->map, ed->portal_p0, (Vec2){wx, wy}, ed->room_layer);
            ed->has_portal_start = 0;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    // Close polygon if clicking back on start vertex
    if (ed->draft_count >= 3 &&
        fabsf(wx - ed->draft_verts[0].x) < 0.001f &&
        fabsf(wy - ed->draft_verts[0].y) < 0.001f) {
        if (ed->platform_draw_mode) {
            input_commit_platform(ed);
            ed->platform_draw_mode = 0;
        } else if (ed->patch_draw_mode) {
            input_commit_patch(ed);
            ed->patch_draw_mode = 0;
        } else {
            commit_sector(&ed->map, ed->draft_verts, ed->draft_count, ed->room_layer);
            ed->selected_sector = ed->map.sector_count - 1;
            ed->selected_platform = -1;
            ed->selected_patch = -1;
        }
        ed->draft_count = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (ed->draft_count > 0 &&
        fabsf(wx - ed->draft_verts[ed->draft_count - 1].x) < 0.001f &&
        fabsf(wy - ed->draft_verts[ed->draft_count - 1].y) < 0.001f) {
        return;
    }

    int max_v = (ed->platform_draw_mode || ed->patch_draw_mode) ? MAX_PLATFORM_VERTS : 256;
    if (ed->draft_count < max_v) {
        Vec2 *tmp = (Vec2 *)realloc(ed->draft_verts, (size_t)(ed->draft_count + 1) * sizeof(Vec2));
        if (tmp) {
            ed->draft_verts = tmp;
            ed->draft_verts[ed->draft_count++] = (Vec2){wx, wy};
        }
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

static void input_on_rbuttondown(HWND hwnd, EditorContext *ed, int sx, int sy) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    int vx = (sx * WIDTH) / rc.right;
    int vy = (sy * HEIGHT) / rc.bottom;

    if (ed->has_portal_start) { ed->has_portal_start = 0; InvalidateRect(hwnd, NULL, FALSE); return; }
    if (ed->draft_count > 0)  { ed->draft_count--; InvalidateRect(hwnd, NULL, FALSE); return; }

    ed->is_panning = 1;
    ed->pan_start_sx = vx;
    ed->pan_start_sy = vy;
    ed->pan_start_cam_x = ed->cam_x;
    ed->pan_start_cam_y = ed->cam_y;
}

static void input_on_rbuttonup(EditorContext *ed) {
    ed->is_panning = 0;
}

static void input_on_mousemove(HWND hwnd, EditorContext *ed, int sx, int sy) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    int vx = (sx * WIDTH) / rc.right;
    int vy = (sy * HEIGHT) / rc.bottom;

    if (ed->is_panning) {
        ed->cam_x = ed->pan_start_cam_x - (float)(vx - ed->pan_start_sx) / ed->cam_zoom;
        ed->cam_y = ed->pan_start_cam_y - (float)(vy - ed->pan_start_sy) / ed->cam_zoom;
    }

    input_screen_to_world(ed, vx, vy, &ed->raw_wx, &ed->raw_wy);
    ed->hover_wx = input_snap_to_grid(ed->raw_wx, ed->grid_size);
    ed->hover_wy = input_snap_to_grid(ed->raw_wy, ed->grid_size);

    InvalidateRect(hwnd, NULL, FALSE);
}

static void input_on_wheel(HWND hwnd, EditorContext *ed, int delta) {
    if (delta > 0) ed->cam_zoom *= 1.15f;
    else           ed->cam_zoom /= 1.15f;
    if (ed->cam_zoom < 4.0f)   ed->cam_zoom = 4.0f;
    if (ed->cam_zoom > 256.0f) ed->cam_zoom = 256.0f;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void input_on_keydown(HWND hwnd, EditorContext *ed, WPARAM wParam, int32_t texture_count) {
    if (!ed) return;
    int ctrl  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    int shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

    if (ctrl && (wParam == VK_OEM_4 || wParam == VK_OEM_6)) {
        if (wParam == VK_OEM_4 && ed->room_layer > -1000000) ed->room_layer--;
        if (wParam == VK_OEM_6 && ed->room_layer < 1000000) ed->room_layer++;
        ed->draft_count = 0;
        ed->has_portal_start = 0;
        ed->selected_sector = -1;
        ed->selected_platform = -1;
        ed->selected_patch = -1;
        ed->selected_wall = -1;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (ctrl && wParam == 'S') {
        if (map_save(EDITOR_MAP_PATH, &ed->map)) {
            SetWindowTextA(hwnd, "2.5D Map Editor - Saved level01.map!");
        } else {
            SetWindowTextA(hwnd, "2.5D Map Editor - Save failed!");
        }
        return;
    }
    if (ctrl && wParam == 'L') {
        if (map_load(EDITOR_MAP_PATH, &ed->map)) {
            ed->draft_count = 0;
            ed->room_layer = input_lowest_room_layer(&ed->map);
            ed->selected_sector = input_first_sector_on_layer(&ed->map, ed->room_layer);
            ed->selected_platform = -1;
            ed->selected_patch = -1;
            ed->selected_wall = -1;
            SetWindowTextA(hwnd, "2.5D Map Editor - Loaded level01.map!");
            InvalidateRect(hwnd, NULL, FALSE);
        } else {
            SetWindowTextA(hwnd, "2.5D Map Editor - Load failed; current map preserved.");
        }
        return;
    }

    if ((!ctrl && wParam == 'L') || (wParam >= '1' && wParam <= '4')) {
        if (wParam == 'L') ed->view_layer = (ed->view_layer + 1) % VIEW_LAYER_COUNT;
        else               ed->view_layer = (int)(wParam - '1');
        ed->selected_platform = -1;
        ed->selected_patch = -1;
        ed->selected_wall = -1;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (wParam == 'U') {
        if (ed->patch_draw_mode) {
            ed->patch_draw_mode = 0;
        } else {
            ed->patch_draw_mode = (ed->view_layer == VIEW_LAYER_CEILING || shift) ? 2 : 1;
            if (ed->view_layer == VIEW_LAYER_PLATFORMS) {
                ed->view_layer = (ed->patch_draw_mode == 2) ? VIEW_LAYER_CEILING : VIEW_LAYER_FLOOR;
            }
        }
        ed->portal_draw_mode = 0;
        ed->platform_draw_mode = 0;
        ed->has_portal_start = 0;
        ed->draft_count = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (wParam == 'M') {
        ed->portal_draw_mode = !ed->portal_draw_mode;
        ed->platform_draw_mode = 0;
        ed->patch_draw_mode = 0;
        ed->has_portal_start = 0;
        ed->draft_count = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (wParam == 'B') {
        ed->platform_draw_mode = !ed->platform_draw_mode;
        ed->portal_draw_mode = 0;
        ed->patch_draw_mode = 0;
        ed->has_portal_start = 0;
        ed->draft_count = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (wParam == 'P') { input_place_or_rotate_player_start(ed, ed->hover_wx, ed->hover_wy); InvalidateRect(hwnd, NULL, FALSE); return; }
    if (wParam == 'K') { input_place_or_cycle_decal(ed, ed->raw_wx, ed->raw_wy); InvalidateRect(hwnd, NULL, FALSE); return; }

    if (wParam == 'O') {
        float lx = input_snap_to_grid(ed->raw_wx, 0.25f);
        float ly = input_snap_to_grid(ed->raw_wy, 0.25f);
        input_toggle_or_place_light(ed, lx, ly);
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    int32_t hover_decal = input_find_decal_near(&ed->map, ed->raw_wx, ed->raw_wy, 0.55f, ed->room_layer);
    if (hover_decal >= 0) {
        Entity *d = &ed->map.entities[hover_decal];
        if (wParam == 'Q') { d->z += 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'A') { d->z -= 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'T') { d->tag = (uint16_t)((d->tag + 1) % 32); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'Y') { d->tag = (uint16_t)((d->tag + 31) % 32); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == VK_OEM_4) {
            float s = (d->angle > 0.05f) ? d->angle : 1.0f;
            d->angle = (s - 0.15f < 0.25f) ? 0.25f : (s - 0.15f);
            InvalidateRect(hwnd, NULL, FALSE); return;
        }
        if (wParam == VK_OEM_6) {
            float s = (d->angle > 0.05f) ? d->angle : 1.0f;
            d->angle = (s + 0.15f > 5.0f) ? 5.0f : (s + 0.15f);
            InvalidateRect(hwnd, NULL, FALSE); return;
        }
    }

    int32_t hover_light = input_find_light_near(&ed->map, ed->raw_wx, ed->raw_wy, 0.55f, ed->room_layer);
    if (hover_light >= 0) {
        Entity *l = &ed->map.entities[hover_light];
        if (wParam == 'C') { l->flags = (uint16_t)((l->flags + 1) % LIGHT_STYLE_COUNT); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'V') { uint16_t pwr = (l->tag > 0) ? l->tag : 135; l->tag = (pwr >= 270) ? 75 : (uint16_t)(pwr + 45); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == VK_OEM_4) { float r = (l->angle > 0.1f) ? l->angle : DEFAULT_LIGHT_RADIUS; l->angle = (r - 0.5f < 1.0f) ? 1.0f : (r - 0.5f); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == VK_OEM_6) { float r = (l->angle > 0.1f) ? l->angle : DEFAULT_LIGHT_RADIUS; l->angle = (r + 0.5f > 20.0f) ? 20.0f : (r + 0.5f); InvalidateRect(hwnd, NULL, FALSE); return; }
    }

    if (ed->selected_wall >= 0 && ed->selected_wall < ed->map.wall_count) {
        if (wParam == 'T') {
            input_cycle_selected_wall_texture(ed, 1, texture_count);
            InvalidateRect(hwnd, NULL, FALSE);
            return;
        }
        if (wParam == 'Y') {
            input_cycle_selected_wall_texture(ed, -1, texture_count);
            InvalidateRect(hwnd, NULL, FALSE);
            return;
        }
        if (wParam == 'G') {
            ed->wall_tex_band = (ed->wall_tex_band + 1) % 3;
            InvalidateRect(hwnd, NULL, FALSE);
            return;
        }
    }

    if (wParam == 'H' && ed->selected_sector >= 0 && ed->selected_sector < ed->map.sector_count) {
        ed->map.sectors[ed->selected_sector].flags ^= SECTOR_FLAG_NO_CEILING;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (wParam == VK_DELETE) {
        if (hover_decal >= 0) {
            memmove(ed->map.entities + hover_decal, ed->map.entities + hover_decal + 1,
                    (size_t)(ed->map.entity_count - (hover_decal + 1)) * sizeof(Entity));
            ed->map.entity_count--;
            InvalidateRect(hwnd, NULL, FALSE);
            return;
        }
        if (ed->selected_patch >= 0)    { input_delete_patch(ed, ed->selected_patch); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (ed->selected_platform >= 0) { input_delete_platform(ed, ed->selected_platform); InvalidateRect(hwnd, NULL, FALSE); return; }
        if (ed->selected_sector >= 0)   { input_delete_sector(ed, ed->selected_sector); InvalidateRect(hwnd, NULL, FALSE); return; }
    }

    if (ed->selected_patch >= 0 && ed->selected_patch < ed->map.patch_count) {
        SurfacePatch *sp = &ed->map.patches[ed->selected_patch];
        if (wParam == 'T') { sp->tex_id = (sp->tex_id + 1) % 32; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'Y') { sp->tex_id = (sp->tex_id + 31) % 32; InvalidateRect(hwnd, NULL, FALSE); return; }
    }

    if (ed->selected_platform >= 0 && ed->selected_platform < ed->map.platform_count) {
        Platform *pl = &ed->map.platforms[ed->selected_platform];
        if (wParam == 'W') { pl->top_z += 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'S') { pl->top_z -= 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'Q') { pl->bottom_z += 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'A') { pl->bottom_z -= 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
    } else if (ed->selected_sector >= 0 && ed->selected_sector < ed->map.sector_count) {
        Sector *sec = &ed->map.sectors[ed->selected_sector];
        if (wParam == 'W') { sec->ceiling_z += 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'S') { sec->ceiling_z -= 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'Q') { sec->floor_z += 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }
        if (wParam == 'A') { sec->floor_z -= 0.25f; InvalidateRect(hwnd, NULL, FALSE); return; }

        int edit_ceil = (ed->view_layer == VIEW_LAYER_CEILING) || (ed->view_layer == VIEW_LAYER_ALL && shift);
        if (wParam == 'R') {
            if (edit_ceil) sec->ceiling_slope += 0.05f; else sec->floor_slope += 0.05f;
            InvalidateRect(hwnd, NULL, FALSE); return;
        }
        if (wParam == 'T') {
            if (edit_ceil) sec->ceiling_slope -= 0.05f; else sec->floor_slope -= 0.05f;
            InvalidateRect(hwnd, NULL, FALSE); return;
        }
        if (wParam == 'G') {
            if (edit_ceil) sec->ceiling_slope_angle += PI * 0.25f; else sec->floor_slope_angle += PI * 0.25f;
            InvalidateRect(hwnd, NULL, FALSE); return;
        }
    }

    if (wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT) {
        int32_t ts = (ed->selected_sector >= 0 && ed->selected_sector < ed->map.sector_count) ? ed->selected_sector : 0;
        if (ts < ed->map.sector_count) {
            int lv = (int)ed->map.sectors[ts].light_level - 15;
            ed->map.sectors[ts].light_level = (uint8_t)((lv < 20) ? 20 : lv);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return;
    }
    if (wParam == VK_OEM_PLUS || wParam == VK_ADD) {
        int32_t ts = (ed->selected_sector >= 0 && ed->selected_sector < ed->map.sector_count) ? ed->selected_sector : 0;
        if (ts < ed->map.sector_count) {
            int lv = (int)ed->map.sectors[ts].light_level + 15;
            ed->map.sectors[ts].light_level = (uint8_t)((lv > 255) ? 255 : lv);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return;
    }

    if (wParam == VK_ESCAPE) {
        ed->draft_count = 0;
        ed->has_portal_start = 0;
        ed->portal_draw_mode = 0;
        ed->platform_draw_mode = 0;
        ed->patch_draw_mode = 0;
        ed->selected_sector = -1;
        ed->selected_platform = -1;
        ed->selected_patch = -1;
        ed->selected_wall = -1;
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

#endif // INPUT_H

