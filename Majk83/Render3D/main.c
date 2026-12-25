#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "config.h"
#include "map.h"
#include "renderer.h"
#include "hud.h"
#include "input.h"
#include "textures.h"
#include "game_input.h"
#include "game_renderer.h"
#include "game_paint.h"

#define MAX_POLY_SPLITS 64
#define EDITOR_TITLE "2.5D Map Editor [Ctrl+[ / Ctrl+]]: Room Level, L/1-4: View"

static BITMAPINFO fb_bmi;
static EditorContext g_ed;

static int g_mode_3d = 0;
static int g_player_spawned = 0;
static Player g_player;
static TextureAtlas g_textures;
static GameInputState g_game_in;
static LARGE_INTEGER g_perf_freq, g_last_time;

static void init_bmi(void) {
    ZeroMemory(&fb_bmi, sizeof(fb_bmi));
    fb_bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    fb_bmi.bmiHeader.biWidth = WIDTH;
    fb_bmi.bmiHeader.biHeight = -HEIGHT;
    fb_bmi.bmiHeader.biPlanes = 1;
    fb_bmi.bmiHeader.biBitCount = 32;
    fb_bmi.bmiHeader.biCompression = BI_RGB;
}

static void editor_toggle_3d_mode(HWND hwnd) {
    if (!g_mode_3d) {
        if (0 >= g_ed.map.sector_count) return;
        g_mode_3d = 1;

        if (!g_player_spawned) {
            const Entity *spawn = NULL;
            for (int32_t i = 0; g_ed.map.entity_count > i; i++) {
                if (g_ed.map.entities[i].type_id == ENTITY_TYPE_PLAYER_START) {
                    spawn = &g_ed.map.entities[i];
                    break;
                }
            }
            player_init_from_entity(&g_player, spawn);
            if (!spawn) {
                g_player.x = g_ed.cam_x;
                g_player.y = g_ed.cam_y;
                g_player.current_sector = gr_find_camera_sector(&g_ed.map, g_player.x, g_player.y, g_player.eye_z, 0);
                if (g_player.current_sector >= 0 && g_ed.map.sector_count > g_player.current_sector) {
                    g_player.z = player_eval_floor_z(&g_ed.map, g_player.current_sector, g_player.x, g_player.y);
                }
                g_player.eye_z = g_player.z + PLAYER_EYE_HEIGHT;
            }
            g_player_spawned = 1;
        } else {
            g_player.current_sector = gr_find_camera_sector(&g_ed.map, g_player.x, g_player.y, g_player.eye_z, g_player.current_sector);
        }

        QueryPerformanceCounter(&g_last_time);
        game_input_set_mouse_lock(hwnd, &g_game_in, 1);
        SetTimer(hwnd, 1, 16, NULL);
    } else {
        g_mode_3d = 0;
        KillTimer(hwnd, 1);
        game_input_set_mouse_lock(hwnd, &g_game_in, 0);
        g_ed.cam_x = g_player.x;
        g_ed.cam_y = g_player.y;
        SetWindowTextA(hwnd, EDITOR_TITLE);
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static int32_t get_or_add_vertex(Map *m, float x, float y) {
    for (int32_t i = 0; m->vertex_count > i; i++) {
        Vec2 *v = m->vertices + i;
        if (fabsf(v->x - x) < 0.001f && fabsf(v->y - y) < 0.001f) return i;
    }
    Vec2 *tmp = (Vec2 *)realloc(m->vertices, (size_t)(m->vertex_count + 1) * sizeof(Vec2));
    if (!tmp) return -1;
    m->vertices = tmp;

    int32_t idx = m->vertex_count++;
    m->vertices[idx] = (Vec2){x, y};
    return idx;
}

static void ensure_clockwise(Vec2 *pts, int count) {
    float area = 0.0f;
    for (int i = 0; count > i; i++) {
        int j = (i + 1) % count;
        area += (pts[j].x - pts[i].x) * (pts[j].y + pts[i].y);
    }
    if (0.0f > area) {
        for (int i = 0; count / 2 > i; i++) {
            Vec2 tmp = pts[i];
            pts[i] = pts[count - 1 - i];
            pts[count - 1 - i] = tmp;
        }
    }
}

static int point_strictly_on_segment(Vec2 p, Vec2 a, Vec2 b) {
    float abx = b.x - a.x, aby = b.y - a.y;
    float apx = p.x - a.x, apy = p.y - a.y;
    if (fabsf(abx * apy - aby * apx) > 0.01f) return 0;

    float dot = apx * abx + apy * aby;
    float len_sq = abx * abx + aby * aby;
    return (dot > 0.001f && len_sq - 0.001f > dot);
}

static void split_walls_at_vertex(
    Map *m, int32_t v_idx, int32_t max_sector, int32_t room_layer, int all_layers
) {
    if (0 > v_idx) return;
    Vec2 p = m->vertices[v_idx];

    for (int32_t s = 0; max_sector > s; s++) {
        Sector *sec = m->sectors + s;
        if (!all_layers && sec->edit_layer != room_layer) continue;
        for (int32_t w_i = sec->first_wall; sec->first_wall + sec->wall_count > w_i; w_i++) {
            Wall *w = m->walls + w_i;
            if (w->v0 == v_idx || w->v1 == v_idx) continue;
            if (all_layers && w->next_sector >= 0) continue;

            Vec2 a = m->vertices[w->v0];
            Vec2 b = m->vertices[w->v1];

            if (point_strictly_on_segment(p, a, b)) {
                int32_t old_v1 = w->v1;
                int32_t old_next_sec = w->next_sector;
                int32_t old_next_wall = w->next_wall;

                Wall *tmp_walls = (Wall *)realloc(m->walls, (size_t)(m->wall_count + 1) * sizeof(Wall));
                if (!tmp_walls) return;
                m->walls = tmp_walls;
                m->wall_count++;

                memmove(m->walls + w_i + 2, m->walls + w_i + 1,
                        (size_t)(m->wall_count - (w_i + 2)) * sizeof(Wall));

                for (int32_t other_s = 0; m->sector_count > other_s; other_s++) {
                    if (other_s != s && m->sectors[other_s].first_wall > w_i) {
                        m->sectors[other_s].first_wall++;
                    }
                }
                for (int32_t k = 0; m->wall_count > k; k++) {
                    if (k != w_i + 1 && m->walls[k].next_wall > w_i) {
                        m->walls[k].next_wall++;
                    }
                }
                for (int32_t k = 0; m->portal_count > k; k++) {
                    if (m->portals[k].wall_a > w_i) m->portals[k].wall_a++;
                    if (m->portals[k].wall_b > w_i) m->portals[k].wall_b++;
                }

                w = m->walls + w_i;
                Wall *new_w = m->walls + w_i + 1;
                *new_w = *w;

                w->v1 = v_idx;
                new_w->v0 = v_idx;
                new_w->v1 = old_v1;
                new_w->next_sector = old_next_sec;
                new_w->next_wall = old_next_wall;

                sec->wall_count++;
                w_i++;
            }
        }
    }
    map_bind_portals(m);
}

static Vec2 *subdivide_polygon_with_existing_verts(const Map *m, Vec2 *pts, int *in_out_count) {
    int count = *in_out_count;
    Vec2 *out = NULL;
    int out_count = 0;

    for (int i = 0; count > i; i++) {
        Vec2 a = pts[i];
        Vec2 b = pts[(i + 1) % count];

        Vec2 *tmp = (Vec2 *)realloc(out, (size_t)(out_count + 1) * sizeof(Vec2));
        if (!tmp) { free(out); return NULL; }
        out = tmp;
        out[out_count++] = a;

        Vec2 splits[MAX_POLY_SPLITS];
        float dists[MAX_POLY_SPLITS];
        int split_count = 0;

        for (int32_t v = 0; m->vertex_count > v; v++) {
            Vec2 p = m->vertices[v];
            if (point_strictly_on_segment(p, a, b) && MAX_POLY_SPLITS > split_count) {
                float dx = p.x - a.x, dy = p.y - a.y;
                splits[split_count] = p;
                dists[split_count] = dx * dx + dy * dy;
                split_count++;
            }
        }

        for (int s0 = 0; split_count - 1 > s0; s0++) {
            for (int s1 = s0 + 1; split_count > s1; s1++) {
                if (dists[s0] > dists[s1]) {
                    float td = dists[s0]; dists[s0] = dists[s1]; dists[s1] = td;
                    Vec2 tp = splits[s0]; splits[s0] = splits[s1]; splits[s1] = tp;
                }
            }
        }

        for (int s = 0; split_count > s; s++) {
            tmp = (Vec2 *)realloc(out, (size_t)(out_count + 1) * sizeof(Vec2));
            if (!tmp) { free(out); return NULL; }
            out = tmp;
            out[out_count++] = splits[s];
        }
    }

    *in_out_count = out_count;
    return out;
}

static void commit_sector(Map *m, Vec2 *pts, int count, int32_t room_layer) {
    if (3 > count) return;
    ensure_clockwise(pts, count);

    int poly_count = count;
    Vec2 *poly = subdivide_polygon_with_existing_verts(m, pts, &poly_count);
    if (!poly) return;

    Sector *tmp_secs = (Sector *)realloc(m->sectors, (size_t)(m->sector_count + 1) * sizeof(Sector));
    if (!tmp_secs) { free(poly); return; }
    m->sectors = tmp_secs;
    int32_t new_sec_idx = m->sector_count;

    for (int i = 0; poly_count > i; i++) {
        int32_t v = get_or_add_vertex(m, poly[i].x, poly[i].y);
        if (v < 0) { free(poly); return; }
        split_walls_at_vertex(m, v, new_sec_idx, room_layer, 0);
    }

    Wall *tmp_walls = (Wall *)realloc(m->walls, (size_t)(m->wall_count + poly_count) * sizeof(Wall));
    if (!tmp_walls) { free(poly); return; }
    m->walls = tmp_walls;

    m->sector_count++;
    int32_t first_wall = m->wall_count;
    m->wall_count += poly_count;

    Sector *sec = m->sectors + new_sec_idx;
    memset(sec, 0, sizeof(Sector));
    sec->first_wall = first_wall;
    sec->wall_count = poly_count;
    sec->edit_layer = room_layer;
    sec->floor_z = (float)room_layer * ROOM_LAYER_HEIGHT;
    sec->ceiling_z = sec->floor_z + ROOM_LAYER_HEIGHT;
    sec->floor_tex = 1;
    sec->ceiling_tex = 2;
    sec->light_level = 200;
    sec->floor_portal_sector = -1;
    sec->ceiling_portal_sector = -1;

    for (int i = 0; poly_count > i; i++) {
        Vec2 p0 = poly[i];
        Vec2 p1 = poly[(i + 1) % poly_count];
        int32_t v0 = get_or_add_vertex(m, p0.x, p0.y);
        int32_t v1 = get_or_add_vertex(m, p1.x, p1.y);

        Wall *w = m->walls + (first_wall + i);
        memset(w, 0, sizeof(Wall));
        w->v0 = v0;
        w->v1 = v1;
        w->next_sector = -1;
        w->next_wall = -1;
        w->middle_tex = 0;
        w->uv_scale_x = 1.0f;
        w->uv_scale_y = 1.0f;
    }

    free(poly);
}

static void editor_create_portal_between(Map *m, Vec2 p0, Vec2 p1, int32_t room_layer) {
    int32_t v0 = get_or_add_vertex(m, p0.x, p0.y);
    int32_t v1 = get_or_add_vertex(m, p1.x, p1.y);
    if (0 > v0 || 0 > v1 || v0 == v1) return;

    split_walls_at_vertex(m, v0, m->sector_count, room_layer, 1);
    split_walls_at_vertex(m, v1, m->sector_count, room_layer, 1);

    int32_t sec_a = -1, wall_a = -1;
    int32_t sec_b = -1, wall_b = -1;

    for (int32_t s = 0; m->sector_count > s; s++) {
        const Sector *sec = m->sectors + s;
        if (sec->edit_layer != room_layer) continue;
        for (int32_t i = 0; sec->wall_count > i; i++) {
            int32_t w_idx = sec->first_wall + i;
            const Wall *w = m->walls + w_idx;
            if ((w->v0 == v0 && w->v1 == v1) || (w->v0 == v1 && w->v1 == v0)) {
                if (0 > sec_a) {
                    sec_a = s;
                    wall_a = w_idx;
                } else if (0 > sec_b && s != sec_a) {
                    sec_b = s;
                    wall_b = w_idx;
                }
            }
        }
    }

    if (sec_a >= 0 && sec_b < 0) {
        const Wall *source = m->walls + wall_a;
        int32_t match_count = 0;
        for (int32_t s = 0; m->sector_count > s; s++) {
            const Sector *sec = m->sectors + s;
            if (sec->edit_layer == room_layer || s == sec_a) continue;
            for (int32_t i = 0; sec->wall_count > i; i++) {
                int32_t w_idx = sec->first_wall + i;
                const Wall *w = m->walls + w_idx;
                if (w->v0 == source->v1 && w->v1 == source->v0) {
                    sec_b = s;
                    wall_b = w_idx;
                    match_count++;
                }
            }
        }
        if (match_count != 1) {
            sec_b = -1;
            wall_b = -1;
        }
    }

    if (0 > sec_a || 0 > sec_b) return;

    for (int32_t i = 0; m->portal_count > i; i++) {
        const Portal *p = &m->portals[i];
        if ((p->wall_a == wall_a && p->wall_b == wall_b) ||
            (p->wall_a == wall_b && p->wall_b == wall_a)) {
            memmove(m->portals + i, m->portals + i + 1,
                    (size_t)(m->portal_count - (i + 1)) * sizeof(Portal));
            m->portal_count--;
            m->walls[wall_a].next_sector = -1;
            m->walls[wall_a].next_wall = -1;
            m->walls[wall_a].middle_tex = 0;
            m->walls[wall_b].next_sector = -1;
            m->walls[wall_b].next_wall = -1;
            m->walls[wall_b].middle_tex = 0;
            map_bind_portals(m);
            return;
        }
    }

    if (m->walls[wall_a].next_sector >= 0 || m->walls[wall_b].next_sector >= 0) return;

    Portal *tmp = (Portal *)realloc(m->portals, (size_t)(m->portal_count + 1) * sizeof(Portal));
    if (!tmp) return;
    m->portals = tmp;

    Portal *np = &m->portals[m->portal_count++];
    np->sector_a = sec_a;
    np->wall_a = wall_a;
    np->sector_b = sec_b;
    np->wall_b = wall_b;
    np->flags = 0;

    map_bind_portals(m);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_SIZE:
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_TIMER:
            if (g_mode_3d) {
                LARGE_INTEGER now;
                QueryPerformanceCounter(&now);
                float dt = (float)(now.QuadPart - g_last_time.QuadPart) / (float)g_perf_freq.QuadPart;
                g_last_time = now;
                if (dt > 0.05f) dt = 0.05f;

                PlayerInput p_in;
                game_input_poll(hwnd, &g_game_in, &p_in, dt);
                player_update(&g_player, &g_ed.map, &p_in, dt);
                textures_update(&g_textures, &g_ed.map, dt);
                gp_update_window_title(hwnd, &g_ed.map);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_TAB && (lParam & (1L << 30)) == 0) {
                editor_toggle_3d_mode(hwnd);
                return 0;
            }
            if (g_mode_3d) {
                if (wParam == VK_ESCAPE) {
                    editor_toggle_3d_mode(hwnd);
                } else if (wParam == 'S' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                    if (map_save(EDITOR_MAP_PATH, &g_ed.map)) {
                        SetWindowTextA(hwnd, "3D Visual Mode - Saved level01.map!");
                    } else {
                        SetWindowTextA(hwnd, "3D Visual Mode - Save failed!");
                    }
                } else if (wParam == 'T') {
                    gp_apply_paint(&g_ed.map, &g_textures, 1, 0);
                } else if (wParam == 'Y') {
                    gp_apply_paint(&g_ed.map, &g_textures, -1, 0);
                } else if (wParam == 'F') {
                    gp_toggle_wall_fit(&g_ed.map);
                } else if (wParam == 'Q') {
                    gp_move_decal_z(&g_ed.map, -0.15f);
                } else if (wParam == 'E') {
                    gp_move_decal_z(&g_ed.map, 0.15f);
                } else if (wParam == VK_OEM_4) {
                    gp_scale_decal(&g_ed.map, -0.15f);
                } else if (wParam == VK_OEM_6) {
                    gp_scale_decal(&g_ed.map, 0.15f);
                } else if (wParam == VK_OEM_PLUS) {
                    gp_apply_paint(&g_ed.map, &g_textures, 0, 15);
                } else if (wParam == VK_OEM_MINUS) {
                    gp_apply_paint(&g_ed.map, &g_textures, 0, -15);
                }
                return 0;
            }
            if (wParam == 'L' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                g_player_spawned = 0;
            }
            input_on_keydown(hwnd, &g_ed, wParam, g_textures.count);
            return 0;

        case WM_LBUTTONDOWN:
            if (g_mode_3d) {
                if (!g_game_in.mouse_locked) {
                    game_input_set_mouse_lock(hwnd, &g_game_in, 1);
                }
                return 0;
            }
            input_on_lbuttondown(hwnd, &g_ed, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;

        case WM_RBUTTONDOWN:
            if (!g_mode_3d) {
                input_on_rbuttondown(hwnd, &g_ed, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            }
            return 0;

        case WM_RBUTTONUP:
            if (!g_mode_3d) {
                input_on_rbuttonup(&g_ed);
            }
            return 0;

        case WM_MOUSEMOVE:
            if (!g_mode_3d) {
                input_on_mousemove(hwnd, &g_ed, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            }
            return 0;

        case WM_MOUSEWHEEL:
            if (g_mode_3d) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                gp_apply_paint(&g_ed.map, &g_textures, (delta > 0) ? 1 : -1, 0);
                return 0;
            }
            input_on_wheel(hwnd, &g_ed, GET_WHEEL_DELTA_WPARAM(wParam));
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            RECT rc;
            GetClientRect(hwnd, &rc);
            SetStretchBltMode(hdc, COLORONCOLOR);

            if (g_mode_3d) {
                render_3d_view(&g_ed.map, &g_player, &g_textures);
                StretchDIBits(hdc, 0, 0, rc.right, rc.bottom,
                              0, 0, WIDTH, HEIGHT,
                              framebuffer, &fb_bmi, DIB_RGB_COLORS, SRCCOPY);
            } else {
                EditorState rs = {
                    .cam_x = g_ed.cam_x,
                    .cam_y = g_ed.cam_y,
                    .cam_zoom = g_ed.cam_zoom,
                    .grid_size = g_ed.grid_size,
                    .hover_wx = g_ed.hover_wx,
                    .hover_wy = g_ed.hover_wy,
                    .map = &g_ed.map,
                    .draft_verts = g_ed.draft_verts,
                    .draft_count = g_ed.draft_count,
                    .selected_sector = g_ed.selected_sector,
                    .selected_platform = g_ed.selected_platform,
                    .selected_patch = g_ed.selected_patch,
                    .selected_wall = g_ed.selected_wall,
                    .wall_tex_band = g_ed.wall_tex_band,
                    .portal_draw_mode = g_ed.portal_draw_mode,
                    .platform_draw_mode = g_ed.platform_draw_mode,
                    .patch_draw_mode = g_ed.patch_draw_mode,
                            .has_portal_start = g_ed.has_portal_start,
                            .portal_p0 = g_ed.portal_p0,
                            .view_layer = g_ed.view_layer,
                            .room_layer = g_ed.room_layer
                };
                render_editor(&rs);
                hud_draw_background();

                StretchDIBits(hdc, 0, 0, rc.right, rc.bottom,
                              0, 0, WIDTH, HEIGHT,
                              framebuffer, &fb_bmi, DIB_RGB_COLORS, SRCCOPY);

                hud_draw_text(hdc, rc.right, rc.bottom, &rs);
            }

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            if (g_mode_3d) {
                KillTimer(hwnd, 1);
                game_input_set_mouse_lock(hwnd, &g_game_in, 0);
            }
            textures_free(&g_textures);
            free(g_ed.draft_verts);
            map_free(&g_ed.map);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int main(void) {
    init_bmi();
    QueryPerformanceFrequency(&g_perf_freq);
    textures_init(&g_textures);

    memset(&g_ed, 0, sizeof(EditorContext));
    g_ed.cam_zoom = 32.0f;
    g_ed.grid_size = 1.0f;
    g_ed.selected_sector = -1;
    g_ed.selected_platform = -1;
    g_ed.selected_patch = -1;
    g_ed.selected_wall = -1;
    g_ed.view_layer = VIEW_LAYER_ALL;
    g_ed.room_layer = 0;
    strcpy(g_ed.map.magic, MAP_MAGIC);
    g_ed.map.version = MAP_VERSION;

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "MapEditorWnd";
    if (!RegisterClassA(&wc)) {
        textures_free(&g_textures);
        map_free(&g_ed.map);
        return 1;
    }

    RECT wr = {0, 0, WIDTH, HEIGHT};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowA("MapEditorWnd", EDITOR_TITLE,
                              WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              CW_USEDEFAULT, CW_USEDEFAULT,
                              wr.right - wr.left, wr.bottom - wr.top,
                              NULL, NULL, hInst, NULL);
    if (!hwnd) {
        textures_free(&g_textures);
        map_free(&g_ed.map);
        return 1;
    }
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}


