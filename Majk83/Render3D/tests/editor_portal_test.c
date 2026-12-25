#include <assert.h>
#include <stdlib.h>

#define main editor_app_main
#include "../main.c"
#undef main

static void init_test_map(Map *map, Vec2 *vertices) {
    const int32_t wall_vertices[10][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 0},
        {5, 2}, {2, 6}, {6, 7}, {7, 5}
    };
    map->vertices = vertices;
    map->vertex_count = 8;
    map->walls = (Wall *)calloc(10, sizeof(Wall));
    map->wall_count = 10;
    map->sectors = (Sector *)calloc(2, sizeof(Sector));
    map->sector_count = 2;
    assert(map->walls && map->sectors);

    for (int32_t i = 0; i < map->wall_count; i++) {
        map->walls[i].v0 = wall_vertices[i][0];
        map->walls[i].v1 = wall_vertices[i][1];
        map->walls[i].next_sector = -1;
        map->walls[i].next_wall = -1;
        map->walls[i].uv_scale_x = 1.0f;
        map->walls[i].uv_scale_y = 1.0f;
    }

    map->sectors[0] = (Sector){
        .first_wall = 0, .wall_count = 6, .floor_z = 0.0f, .ceiling_z = 8.0f, .edit_layer = 0
    };
    map->sectors[1] = (Sector){
        .first_wall = 6, .wall_count = 4, .floor_z = 4.0f, .ceiling_z = 8.0f, .edit_layer = 1
    };
}

static void assert_linked(const Map *map) {
    assert(map->portal_count == 1);
    const Portal *portal = &map->portals[0];
    assert(portal->sector_a == 0 && portal->sector_b == 1);
    const Wall *a = &map->walls[portal->wall_a];
    const Wall *b = &map->walls[portal->wall_b];
    assert(a->next_sector == 1 && b->next_sector == 0);
    assert(a->v0 == b->v1 && a->v1 == b->v0);
}

static void test_cross_layer_portal_and_same_layer_toggle(void) {
    Vec2 vertices[8] = {
        {-5.0f, -5.0f}, {-5.0f, 5.0f}, {5.0f, 5.0f}, {5.0f, -2.0f},
        {5.0f, -4.0f}, {5.0f, -5.0f}, {15.0f, 5.0f}, {15.0f, -5.0f}
    };
    Map map = {0};
    init_test_map(&map, vertices);

    editor_create_portal_between(&map, (Vec2){5.0f, -2.0f}, (Vec2){5.0f, -4.0f}, 0);
    assert_linked(&map);
    assert(map.sectors[1].wall_count == 6);

    editor_create_portal_between(&map, (Vec2){5.0f, -2.0f}, (Vec2){5.0f, -4.0f}, 0);
    assert(map.portal_count == 0);

    map.sectors[1].edit_layer = 0;
    editor_create_portal_between(&map, (Vec2){5.0f, -2.0f}, (Vec2){5.0f, -4.0f}, 0);
    assert_linked(&map);
    editor_create_portal_between(&map, (Vec2){5.0f, -2.0f}, (Vec2){5.0f, -4.0f}, 0);
    assert(map.portal_count == 0);

    free(map.portals);
    free(map.sectors);
    free(map.walls);
}

static void test_layer_specific_wall_selection_and_texture_bands(void) {
    Vec2 vertices[8] = {
        {-5.0f, -5.0f}, {-5.0f, 5.0f}, {5.0f, 5.0f}, {5.0f, -2.0f},
        {5.0f, -4.0f}, {5.0f, -5.0f}, {15.0f, 5.0f}, {15.0f, -5.0f}
    };
    Map map = {0};
    init_test_map(&map, vertices);
    editor_create_portal_between(&map, (Vec2){5.0f, -2.0f}, (Vec2){5.0f, -4.0f}, 0);

    int32_t lower_wall = input_find_wall_near(&map, 5.0f, -3.0f, 0.2f, 0);
    int32_t upper_wall = input_find_wall_near(&map, 5.0f, -3.0f, 0.2f, 1);
    assert(lower_wall >= 0 && upper_wall >= 0 && lower_wall != upper_wall);

    EditorContext ed = {0};
    ed.map = map;
    ed.selected_wall = lower_wall;
    ed.wall_tex_band = 1;
    int32_t initial_upper = map.walls[lower_wall].upper_tex;
    input_cycle_selected_wall_texture(&ed, 1, 32);
    assert(map.walls[lower_wall].upper_tex == (initial_upper + 1) % 32);
    input_cycle_selected_wall_texture(&ed, -1, 32);
    assert(map.walls[lower_wall].upper_tex == initial_upper);

    ed.wall_tex_band = 2;
    int32_t initial_lower = map.walls[lower_wall].lower_tex;
    input_cycle_selected_wall_texture(&ed, 1, 32);
    assert(map.walls[lower_wall].lower_tex == (initial_lower + 1) % 32);

    map.sectors[1].edit_layer = 0;
    int32_t left_side_wall = input_find_wall_near(&map, 4.9f, -3.0f, 0.2f, 0);
    int32_t right_side_wall = input_find_wall_near(&map, 5.1f, -3.0f, 0.2f, 0);
    assert(left_side_wall >= 0 && right_side_wall >= 0);
    assert(left_side_wall != right_side_wall);

    ed.selected_wall = left_side_wall;
    ed.wall_tex_band = 1;
    int32_t opposite_side_tex = map.walls[right_side_wall].upper_tex;
    input_cycle_selected_wall_texture(&ed, 1, 32);
    assert(map.walls[right_side_wall].upper_tex == opposite_side_tex);

    free(map.portals);
    free(map.sectors);
    free(map.walls);
}

static void test_nearest_3d_aim_target_wins(void) {
    g_aim_target = (AimTarget){AIM_HIT_NONE, -1, -1, -1, -1};
    g_aim_target_depth = 1e30f;
    gr_set_aim_target((AimTarget){AIM_HIT_MID_WALL, 0, 2, -1, -1}, 8.0f);
    gr_set_aim_target((AimTarget){AIM_HIT_LOWER_WALL, 1, 8, -1, -1}, 4.0f);
    gr_set_aim_target((AimTarget){AIM_HIT_UPPER_WALL, 2, 12, -1, -1}, 6.0f);
    assert(g_aim_target.type == AIM_HIT_LOWER_WALL);
    assert(g_aim_target.sector_id == 1 && g_aim_target.wall_idx == 8);
}

int main(void) {
    test_cross_layer_portal_and_same_layer_toggle();
    test_layer_specific_wall_selection_and_texture_bands();
    test_nearest_3d_aim_target_wins();
    return 0;
}
