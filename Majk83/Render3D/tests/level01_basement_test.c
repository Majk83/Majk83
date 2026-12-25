#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "../map.h"
#include "../player.h"

static int nearly_equal(float a, float b) {
    return fabsf(a - b) < 0.05f;
}

static int32_t find_sector(
    const Map *map, int32_t layer, float floor_z, float ceiling_z, float x, float y
) {
    for (int32_t i = 0; i < map->sector_count; i++) {
        const Sector *sector = &map->sectors[i];
        if (sector->edit_layer == layer &&
            nearly_equal(sector->floor_z, floor_z) &&
            nearly_equal(sector->ceiling_z, ceiling_z) &&
            player_point_in_sector(map, i, x, y)) return i;
    }
    return -1;
}

static int sector_has_neighbor(const Map *map, int32_t sector_id, int32_t neighbor_id) {
    const Sector *sector = &map->sectors[sector_id];
    for (int32_t i = 0; i < sector->wall_count; i++) {
        if (map->walls[sector->first_wall + i].next_sector == neighbor_id) return 1;
    }
    return 0;
}

static void move_to(Player *player, const Map *map, float x, float y) {
    for (int i = 0; i < 3000; i++) {
        float dx = x - player->x;
        float dy = y - player->y;
        if (dx * dx + dy * dy < 0.08f * 0.08f) {
            PlayerInput idle = {0};
            for (int settle = 0; settle < 30; settle++) {
                player_update(player, map, &idle, 0.02f);
            }
            return;
        }
        player->angle = atan2f(dy, dx);
        PlayerInput input = {.forward = 1.0f};
        player_update(player, map, &input, 0.02f);
    }
    fprintf(stderr, "Could not reach (%.2f, %.2f); player at (%.2f, %.2f, %.2f), sector %d\n",
            x, y, player->x, player->y, player->z, player->current_sector);
    assert(0 && "player could not reach basement staircase checkpoint");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    Map map = {0};
    assert(map_load(argv[1], &map));

    int32_t courtyard = find_sector(&map, 0, 0.0f, 8.0f, 0.0f, 0.0f);
    int32_t nave = find_sector(&map, 0, 0.0f, 12.0f, 0.0f, 30.0f);
    int32_t choir = find_sector(&map, 0, 0.0f, 10.0f, 0.0f, 46.0f);
    int32_t tower = find_sector(&map, 0, 0.0f, 18.0f, 17.0f, 31.0f);
    int32_t gallery = find_sector(&map, 1, 4.0f, 12.0f, 17.0f, 42.0f);
    int32_t catacombs = find_sector(&map, -1, -4.0f, 0.0f, 0.0f, -40.0f);
    int32_t west_crypt = find_sector(&map, -1, -4.0f, 0.0f, -22.0f, -47.0f);
    int32_t east_ossuary = find_sector(&map, -1, -4.0f, 0.0f, 22.0f, -47.0f);
    assert(courtyard == 0 && nave == 1 && choir == 2 && tower == 3 &&
           gallery == 4 && catacombs == 13 && west_crypt == 14 && east_ossuary == 15);
    assert(map.sector_count == 16 && map.portal_count == 15);
    assert(map.platform_count == 13);
    assert((map.sectors[courtyard].flags & SECTOR_FLAG_NO_CEILING) != 0);
    assert(sector_has_neighbor(&map, courtyard, nave));
    assert(sector_has_neighbor(&map, nave, choir));
    assert(sector_has_neighbor(&map, nave, tower));
    assert(sector_has_neighbor(&map, tower, gallery));
    assert(sector_has_neighbor(&map, courtyard, 5));
    assert(sector_has_neighbor(&map, 12, catacombs));
    assert(sector_has_neighbor(&map, catacombs, west_crypt));
    assert(sector_has_neighbor(&map, catacombs, east_ossuary));

    for (int32_t i = 1; i <= 8; i++) {
        int32_t stair = 4 + i;
        int32_t previous = (i == 1) ? courtyard : stair - 1;
        assert(map.sectors[stair].edit_layer == -1);
        assert(nearly_equal(map.sectors[stair].floor_z, -0.5f * (float)i));
        assert(sector_has_neighbor(&map, previous, stair));
    }

    int tower_steps = 0, tower_landings = 0;
    for (int32_t i = 0; i < map.platform_count; i++) {
        const Platform *platform = &map.platforms[i];
        if (platform->sector_id != tower) continue;
        if (nearly_equal(platform->top_z - platform->bottom_z, 0.4f)) {
            tower_steps++;
        }
        if (nearly_equal(platform->top_z, 4.0f)) tower_landings++;
    }
    assert(tower_steps == 10 && tower_landings == 2);

    Entity *spawn = NULL;
    for (int32_t i = 0; i < map.entity_count; i++) {
        if (map.entities[i].type_id == ENTITY_TYPE_PLAYER_START) {
            spawn = &map.entities[i];
            break;
        }
    }
    assert(spawn && spawn->sector_id == courtyard);
    Player player = {0};
    player_init_from_entity(&player, spawn);

    move_to(&player, &map, 0.0f, 18.0f);
    move_to(&player, &map, 0.0f, 22.0f);
    assert(player.current_sector == nave);
    move_to(&player, &map, 0.0f, 41.0f);
    move_to(&player, &map, 0.0f, 43.0f);
    assert(player.current_sector == choir);
    move_to(&player, &map, 0.0f, 22.0f);
    assert(player.current_sector == nave);

    move_to(&player, &map, 11.5f, 31.0f);
    move_to(&player, &map, 13.5f, 31.0f);
    move_to(&player, &map, 13.5f, 26.5f);
    move_to(&player, &map, 17.0f, 26.5f);
    assert(player.current_sector == tower);
    move_to(&player, &map, 17.0f, 26.5f);
    for (int step = 0; step < 10; step++) {
        move_to(&player, &map, 17.0f, 27.5f + (float)step);
        assert(nearly_equal(player.z, 0.4f * (float)(step + 1)));
    }
    move_to(&player, &map, 17.0f, 37.5f);
    move_to(&player, &map, 17.0f, 40.0f);
    assert(player.current_sector == gallery && nearly_equal(player.z, 4.0f));
    move_to(&player, &map, 17.0f, 37.5f);
    for (int step = 9; step >= 0; step--) {
        move_to(&player, &map, 17.0f, 27.5f + (float)step);
        assert(nearly_equal(player.z, 0.4f * (float)(step + 1)));
    }
    move_to(&player, &map, 17.0f, 26.5f);
    move_to(&player, &map, 13.5f, 26.5f);
    move_to(&player, &map, 13.5f, 31.0f);
    move_to(&player, &map, 11.5f, 31.0f);
    assert(player.current_sector == nave);
    move_to(&player, &map, 0.0f, 18.0f);
    assert(player.current_sector == courtyard);

    move_to(&player, &map, 0.0f, -18.0f);
    for (int32_t i = 1; i <= 8; i++) {
        float y = -20.0f - 1.25f * ((float)i - 0.5f);
        move_to(&player, &map, 0.0f, y);
        assert(player.current_sector == 4 + i);
        assert(nearly_equal(player.z, -0.5f * (float)i));
    }

    move_to(&player, &map, 0.0f, -40.0f);
    assert(player.current_sector == catacombs && nearly_equal(player.z, -4.0f));
    move_to(&player, &map, -20.0f, -47.0f);
    assert(player.current_sector == west_crypt);
    move_to(&player, &map, 20.0f, -47.0f);
    assert(player.current_sector == east_ossuary);
    move_to(&player, &map, 0.0f, -40.0f);
    assert(player.current_sector == catacombs);

    for (int32_t i = 8; i >= 1; i--) {
        float y = -20.0f - 1.25f * ((float)i - 0.5f);
        move_to(&player, &map, 0.0f, y);
        assert(player.current_sector == 4 + i);
        assert(nearly_equal(player.z, -0.5f * (float)i));
    }
    move_to(&player, &map, 0.0f, -18.0f);
    assert(player.current_sector == courtyard && nearly_equal(player.z, 0.0f));

    map_free(&map);
    return 0;
}
