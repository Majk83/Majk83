#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../map.h"
#include "../game_renderer.h"

static int nearly_equal(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

static int32_t find_sector(
    const Map *map, int32_t layer, float floor_z, float ceiling_z, float x, float y
) {
    for (int32_t s = 0; s < map->sector_count; s++) {
        const Sector *sector = &map->sectors[s];
        if (sector->edit_layer == layer &&
            nearly_equal(sector->floor_z, floor_z) &&
            nearly_equal(sector->ceiling_z, ceiling_z) &&
            player_point_in_sector(map, s, x, y)) return s;
    }
    return -1;
}

static void move_to(Player *player, const Map *map, float x, float y) {
    for (int i = 0; i < 2500; i++) {
        float dx = x - player->x;
        float dy = y - player->y;
        if (dx * dx + dy * dy < 0.08f * 0.08f) return;
        player->angle = atan2f(dy, dx);
        PlayerInput input = {.forward = 1.0f};
        player_update(player, map, &input, 0.02f);
    }
    assert(0 && "player could not reach a staircase checkpoint");
}

static void move_to_stair_step(Player *player, const Map *map, int step) {
    float angle = (180.0f + 22.5f * ((float)step + 0.5f)) * 0.01745329251994329577f;
    move_to(player, map, 14.0f + cosf(angle) * 2.1f, sinf(angle) * 2.1f);
}

static int sector_has_neighbor(const Map *map, int32_t sector_id, int32_t neighbor_id) {
    const Sector *sector = &map->sectors[sector_id];
    for (int32_t i = 0; i < sector->wall_count; i++) {
        if (map->walls[sector->first_wall + i].next_sector == neighbor_id) return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    Map map = {0};
    assert(map_load(argv[1], &map));

    int32_t basement = find_sector(&map, -1, -4.0f, 0.0f, 0.0f, 0.0f);
    int32_t upper = find_sector(&map, 1, 4.0f, 8.0f, 0.0f, 0.0f);
    int32_t ground_corridor = find_sector(&map, 0, 0.0f, 4.0f, 8.0f, 0.0f);
    int32_t upper_corridor = find_sector(&map, 1, 4.0f, 8.0f, 12.0f, 6.0f);
    int32_t tower = find_sector(&map, 0, -4.0f, 8.0f, 14.0f, 0.0f);
    int32_t basement_corridor = find_sector(&map, -1, -4.0f, 0.0f, 12.0f, -7.0f);
    int32_t basement_vault = find_sector(&map, -1, -4.0f, 0.0f, 22.0f, -10.0f);
    int32_t courtyard = find_sector(&map, 0, 0.0f, 4.0f, 23.0f, 0.0f);
    assert(basement >= 0 && upper >= 0 && ground_corridor >= 0 &&
           upper_corridor >= 0 && tower >= 0 && basement_corridor >= 0 &&
           basement_vault >= 0 && courtyard >= 0);
    assert(sector_has_neighbor(&map, ground_corridor, tower));
    assert(sector_has_neighbor(&map, upper_corridor, tower));
    assert(sector_has_neighbor(&map, tower, courtyard));
    assert(sector_has_neighbor(&map, tower, basement_vault));
    assert(sector_has_neighbor(&map, basement_corridor, basement_vault));
    assert((map.sectors[courtyard].flags & SECTOR_FLAG_NO_CEILING) != 0);
    assert(nearly_equal(map.sectors[basement].floor_z, -4.0f));
    assert(nearly_equal(map.sectors[upper].floor_z, 4.0f));
    assert(gr_find_camera_sector(&map, 0.0f, 0.0f, PLAYER_EYE_HEIGHT, 0) == 0);
    assert(gr_find_camera_sector(&map, 0.0f, 0.0f, 4.0f + PLAYER_EYE_HEIGHT, -1) == upper);
    assert(gr_find_camera_sector(&map, 0.0f, 0.0f, -4.0f + PLAYER_EYE_HEIGHT, -1) == basement);
    memset(sector_visited, 0, sizeof(sector_visited));
    assert(!gr_sector_visible_in_exterior_pass(&map, upper, 0));
    assert(gr_sector_visible_in_exterior_pass(&map, ground_corridor, 0));
    sector_visited[upper] = 1;
    assert(gr_sector_visible_in_exterior_pass(&map, upper, 0));
    sector_visited[upper] = 0;

    int stair_count = 0;
    int basement_lights = 0, upper_lights = 0, vault_lights = 0, courtyard_lights = 0;
    int basement_sprites = 0, upper_sprites = 0, tower_sprites = 0;
    int vault_sprites = 0, courtyard_sprites = 0;
    for (int32_t i = 0; i < map.platform_count; i++) {
        const Platform *platform = &map.platforms[i];
        if (platform->sector_id == tower &&
            platform->top_z > -4.0f && platform->top_z <= 4.0f &&
            platform->vert_count == 4 &&
            fabsf((platform->top_z - platform->bottom_z) - 0.20f) < 0.01f) {
            stair_count++;
            for (int side = 0; side < platform->vert_count; side++) {
                assert(platform->side_tex[side] == 10);
            }
        }
    }
    for (int32_t i = 0; i < map.entity_count; i++) {
        const Entity *entity = &map.entities[i];
        if (entity->sector_id == basement &&
            (entity->type_id == ENTITY_TYPE_LIGHT_STATIC || entity->type_id == ENTITY_TYPE_LIGHT_FLICKER)) {
            basement_lights++;
        }
        if (entity->sector_id == upper &&
            (entity->type_id == ENTITY_TYPE_LIGHT_STATIC || entity->type_id == ENTITY_TYPE_LIGHT_FLICKER)) {
            upper_lights++;
        }
        if (entity->sector_id == basement_vault &&
            (entity->type_id == ENTITY_TYPE_LIGHT_STATIC || entity->type_id == ENTITY_TYPE_LIGHT_FLICKER)) {
            vault_lights++;
        }
        if (entity->sector_id == courtyard &&
            (entity->type_id == ENTITY_TYPE_LIGHT_STATIC || entity->type_id == ENTITY_TYPE_LIGHT_FLICKER)) {
            courtyard_lights++;
        }
        if (entity->type_id == ENTITY_TYPE_DECAL) {
            if (entity->sector_id == basement) basement_sprites++;
            if (entity->sector_id == upper) upper_sprites++;
            if (entity->sector_id == tower) tower_sprites++;
            if (entity->sector_id == basement_vault) vault_sprites++;
            if (entity->sector_id == courtyard) courtyard_sprites++;
        }
    }
    assert(stair_count == 32);
    assert(basement_lights >= 2 && upper_lights >= 2);
    assert(basement_sprites >= 2 && upper_sprites >= 2 && tower_sprites >= 1);
    assert(vault_lights >= 1 && courtyard_lights >= 1);
    assert(vault_sprites >= 1 && courtyard_sprites >= 1);

    Entity spawn = {0.0f, 0.0f, -4.0f, -1.57079632679f, basement, ENTITY_TYPE_PLAYER_START, 0, 0};
    Player player = {0};
    player_init_from_entity(&player, &spawn);

    move_to(&player, &map, 0.0f, -7.0f);
    move_to(&player, &map, 5.5f, -7.0f);
    move_to(&player, &map, 12.0f, -7.0f);
    move_to(&player, &map, 14.0f, -4.5f);
    assert(player.current_sector == tower);

    for (int step = 0; step < 16; step++) move_to_stair_step(&player, &map, step);
    assert(player.z > -0.1f && player.z < 0.3f);

    move_to(&player, &map, 9.5f, 0.0f);
    assert(player.current_sector == ground_corridor);
    move_to(&player, &map, 5.5f, 0.0f);
    assert(player.current_sector == 0);
    move_to(&player, &map, 9.5f, 0.0f);
    move_to(&player, &map, 10.5f, 0.0f);
    assert(player.current_sector == tower);

    for (int step = 16; step < 32; step++) move_to_stair_step(&player, &map, step);
    assert(player.z > 3.9f && player.z < 4.1f);
    move_to(&player, &map, 12.0f, 6.0f);
    assert(player.current_sector == upper_corridor);
    move_to(&player, &map, 5.5f, 6.0f);
    move_to(&player, &map, 5.5f, 4.5f);
    assert(player.current_sector == upper);

    Entity courtyard_spawn = {9.5f, 4.3f, 0.0f, 0.0f, ground_corridor, ENTITY_TYPE_PLAYER_START, 0, 0};
    Player courtyard_player = {0};
    player_init_from_entity(&courtyard_player, &courtyard_spawn);
    move_to(&courtyard_player, &map, 23.0f, 4.3f);
    assert(courtyard_player.current_sector == courtyard);
    assert(nearly_equal(courtyard_player.z, 0.0f));

    Entity vault_spawn = {16.0f, -4.5f, -4.0f, 0.0f, tower, ENTITY_TYPE_PLAYER_START, 0, 0};
    Player vault_player = {0};
    player_init_from_entity(&vault_player, &vault_spawn);
    move_to(&vault_player, &map, 22.0f, -10.0f);
    assert(vault_player.current_sector == basement_vault);

    map_free(&map);
    return 0;
}
