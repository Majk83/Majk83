#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../map.h"
#include "../lights.h"
#include "../player.h"

static int nearly_equal(float a, float b) {
    return fabsf(a - b) < 0.0001f;
}

static void write_bad_map(const char *path) {
    FILE *file = fopen(path, "w");
    assert(file);
    fputs("MAP1 4\nCOUNTS -1 0 0 0 0 0\n", file);
    assert(fclose(file) == 0);
}

static void write_version_two_map(const char *path) {
    FILE *file = fopen(path, "w");
    assert(file);
    fputs(
        "MAP1 2\n"
        "COUNTS 4 4 1 0 0 0\n"
        "V 0 0\nV 0 4\nV 4 4\nV 4 0\n"
        "W 0 1 -1 -1 0 0 0 0 0 1 1 0\n"
        "W 1 2 -1 -1 0 0 0 0 0 1 1 0\n"
        "W 2 3 -1 -1 0 0 0 0 0 1 1 0\n"
        "W 3 0 -1 -1 0 0 0 0 0 1 1 0\n"
        "S 0 4 8 12 0 0 1 2 0 0 0 0 0 200 0 -1 -1 0 0 0 0\n",
        file);
    assert(fclose(file) == 0);
}

static void test_diagonal_speed(void) {
    Vec2 vertices[4] = {{0.0f, 0.0f}, {0.0f, 100.0f}, {100.0f, 100.0f}, {100.0f, 0.0f}};
    Wall walls[4] = {
        {.v0 = 0, .v1 = 1, .next_sector = -1},
        {.v0 = 1, .v1 = 2, .next_sector = -1},
        {.v0 = 2, .v1 = 3, .next_sector = -1},
        {.v0 = 3, .v1 = 0, .next_sector = -1}
    };
    Sector sectors[1] = {
        {.first_wall = 0, .wall_count = 4, .floor_z = 0.0f, .ceiling_z = 8.0f}
    };
    Map map = {
        .vertices = vertices, .vertex_count = 4,
        .walls = walls, .wall_count = 4,
        .sectors = sectors, .sector_count = 1
    };
    Player straight, diagonal;
    player_init_from_entity(&straight, NULL);
    straight.x = 50.0f;
    straight.y = 50.0f;
    straight.current_sector = 0;
    diagonal = straight;

    PlayerInput forward = {.forward = 1.0f};
    PlayerInput forward_and_strafe = {.forward = 1.0f, .strafe = 1.0f};
    player_update(&straight, &map, &forward, 0.1f);
    player_update(&diagonal, &map, &forward_and_strafe, 0.1f);

    float straight_dist = sqrtf((straight.x - 50.0f) * (straight.x - 50.0f) +
                                (straight.y - 50.0f) * (straight.y - 50.0f));
    float diagonal_dist = sqrtf((diagonal.x - 50.0f) * (diagonal.x - 50.0f) +
                                (diagonal.y - 50.0f) * (diagonal.y - 50.0f));
    assert(nearly_equal(straight_dist, diagonal_dist));
}

static void test_portal_light_propagation(void) {
    Vec2 vertices[12] = {
        {0, 0}, {0, 4}, {4, 4}, {4, 0},
        {4, 0}, {4, 4}, {8, 4}, {8, 0},
        {8, 0}, {8, 4}, {12, 4}, {12, 0}
    };
    Wall walls[12];
    Sector sectors[3] = {
        {.first_wall = 0, .wall_count = 4, .floor_z = 0, .ceiling_z = 4, .light_level = 100},
        {.first_wall = 4, .wall_count = 4, .floor_z = 0, .ceiling_z = 4, .light_level = 100},
        {.first_wall = 8, .wall_count = 4, .floor_z = 0, .ceiling_z = 4, .light_level = 100}
    };
    for (int s = 0; s < 3; s++) {
        for (int w = 0; w < 4; w++) {
            walls[s * 4 + w] = (Wall){
                .v0 = s * 4 + w,
                .v1 = s * 4 + ((w + 1) % 4),
                .next_sector = -1,
                .next_wall = -1
            };
        }
    }
    Portal portals[2] = {
        {.sector_a = 0, .wall_a = 2, .sector_b = 1, .wall_b = 4},
        {.sector_a = 1, .wall_a = 6, .sector_b = 2, .wall_b = 8}
    };
    Entity light = {
        .x = 2.0f, .y = 2.0f, .z = 2.0f, .angle = 20.0f,
        .sector_id = 0, .type_id = ENTITY_TYPE_LIGHT_STATIC, .tag = 100
    };
    Map map = {
        .vertices = vertices, .vertex_count = 12,
        .walls = walls, .wall_count = 12,
        .sectors = sectors, .sector_count = 3,
        .portals = portals, .portal_count = 2,
        .entities = &light, .entity_count = 1
    };

    map_bind_portals(&map);
    lights_prepare(&map, 0.0f, 2.0f, 2.0f);
    float r, g, b;
    lights_eval_point(&map, 2, 10.0f, 2.0f, &r, &g, &b);
    assert(r > 0.0f && g > 0.0f && b > 0.0f);
}

int main(int argc, char **argv) {
    assert(argc == 5);

    Map legacy = {0};
    assert(map_load(argv[1], &legacy));
    assert(legacy.version <= MAP_VERSION);
    assert(legacy.sector_count > 0);

    Map round_trip = {0};
    round_trip = legacy;
    memset(&legacy, 0, sizeof(legacy));
    Sector *sector = &round_trip.sectors[0];
    sector->edit_layer = 7;
    sector->ceiling_spin_speed = 0.25f;
    sector->ceiling_scroll_x = 1.5f;
    sector->ceiling_scroll_y = -2.0f;
    sector->tag_param = 3.75f;
    sector->special = 42;
    assert(map_save(argv[2], &round_trip));

    Map loaded = {0};
    assert(map_load(argv[2], &loaded));
    assert(loaded.version == 4);
    assert(loaded.sector_count == round_trip.sector_count);
    assert(loaded.sectors[0].edit_layer == 7);
    assert(nearly_equal(loaded.sectors[0].ceiling_spin_speed, 0.25f));
    assert(nearly_equal(loaded.sectors[0].ceiling_scroll_x, 1.5f));
    assert(nearly_equal(loaded.sectors[0].ceiling_scroll_y, -2.0f));
    assert(nearly_equal(loaded.sectors[0].tag_param, 3.75f));
    assert(loaded.sectors[0].special == 42);

    Vec2 *preserved_vertices = loaded.vertices;
    int32_t preserved_sector_count = loaded.sector_count;
    write_bad_map(argv[3]);
    assert(!map_load(argv[3], &loaded));
    assert(loaded.vertices == preserved_vertices);
    assert(loaded.sector_count == preserved_sector_count);

    write_version_two_map(argv[4]);
    Map version_two = {0};
    assert(map_load(argv[4], &version_two));
    assert(version_two.version == 2);
    assert(version_two.sector_count == 1);
    assert(version_two.sectors[0].edit_layer == 2);

    test_diagonal_speed();
    test_portal_light_propagation();

    map_free(&version_two);
    map_free(&loaded);
    map_free(&round_trip);
    return 0;
}
