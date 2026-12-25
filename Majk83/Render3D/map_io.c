#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "map.h"

#define MAP_MAX_VERTICES 262144
#define MAP_MAX_WALLS 262144
#define MAP_MAX_SECTORS 16384
#define MAP_MAX_PORTALS 262144
#define MAP_MAX_ENTITIES 65536
#define MAP_MAX_PLATFORMS 65536
#define MAP_MAX_PATCHES 65536
#define MAP_MAX_EDIT_LAYER 1000000

static int map_validate(const Map *map) {
    if (!map ||
        map->vertex_count < 0 || map->vertex_count > MAP_MAX_VERTICES ||
        map->wall_count < 0 || map->wall_count > MAP_MAX_WALLS ||
        map->sector_count < 0 || map->sector_count > MAP_MAX_SECTORS ||
        map->portal_count < 0 || map->portal_count > MAP_MAX_PORTALS ||
        map->entity_count < 0 || map->entity_count > MAP_MAX_ENTITIES ||
        map->platform_count < 0 || map->platform_count > MAP_MAX_PLATFORMS ||
        map->patch_count < 0 || map->patch_count > MAP_MAX_PATCHES) {
        return 0;
    }
    if ((map->vertex_count && !map->vertices) ||
        (map->wall_count && !map->walls) ||
        (map->sector_count && !map->sectors) ||
        (map->portal_count && !map->portals) ||
        (map->entity_count && !map->entities) ||
        (map->platform_count && !map->platforms) ||
        (map->patch_count && !map->patches)) {
        return 0;
    }

    for (int32_t i = 0; i < map->vertex_count; i++) {
        if (!isfinite(map->vertices[i].x) || !isfinite(map->vertices[i].y)) return 0;
    }
    for (int32_t i = 0; i < map->wall_count; i++) {
        const Wall *w = &map->walls[i];
        if (w->v0 < 0 || w->v0 >= map->vertex_count ||
            w->v1 < 0 || w->v1 >= map->vertex_count ||
            !isfinite(w->uv_offset_x) || !isfinite(w->uv_offset_y) ||
            !isfinite(w->uv_scale_x) || !isfinite(w->uv_scale_y)) {
            return 0;
        }
    }
    for (int32_t i = 0; i < map->sector_count; i++) {
        const Sector *s = &map->sectors[i];
        int64_t end = (int64_t)s->first_wall + s->wall_count;
        if (s->first_wall < 0 || s->wall_count < 3 || end > map->wall_count ||
            s->edit_layer < -MAP_MAX_EDIT_LAYER || s->edit_layer > MAP_MAX_EDIT_LAYER ||
            !isfinite(s->floor_z) || !isfinite(s->ceiling_z) ||
            !isfinite(s->floor_slope) || !isfinite(s->ceiling_slope) ||
            !isfinite(s->floor_slope_angle) || !isfinite(s->ceiling_slope_angle) ||
            !isfinite(s->floor_tex_angle) || !isfinite(s->ceiling_tex_angle) ||
            !isfinite(s->floor_spin_speed) || !isfinite(s->ceiling_spin_speed) ||
            !isfinite(s->floor_scroll_x) || !isfinite(s->floor_scroll_y) ||
            !isfinite(s->ceiling_scroll_x) || !isfinite(s->ceiling_scroll_y) ||
            !isfinite(s->tag_param)) {
            return 0;
        }
    }
    for (int32_t i = 0; i < map->portal_count; i++) {
        const Portal *p = &map->portals[i];
        if (p->sector_a < 0 || p->sector_a >= map->sector_count ||
            p->sector_b < 0 || p->sector_b >= map->sector_count ||
            p->wall_a < 0 || p->wall_a >= map->wall_count ||
            p->wall_b < 0 || p->wall_b >= map->wall_count) {
            return 0;
        }
        const Sector *a = &map->sectors[p->sector_a];
        const Sector *b = &map->sectors[p->sector_b];
        if (p->wall_a < a->first_wall || p->wall_a >= a->first_wall + a->wall_count ||
            p->wall_b < b->first_wall || p->wall_b >= b->first_wall + b->wall_count) {
            return 0;
        }
    }
    for (int32_t i = 0; i < map->entity_count; i++) {
        const Entity *e = &map->entities[i];
        if ((e->sector_id < -1 || e->sector_id >= map->sector_count) ||
            !isfinite(e->x) || !isfinite(e->y) || !isfinite(e->z) || !isfinite(e->angle)) {
            return 0;
        }
    }
    for (int32_t i = 0; i < map->platform_count; i++) {
        const Platform *pl = &map->platforms[i];
        if (pl->sector_id < 0 || pl->sector_id >= map->sector_count ||
            pl->vert_count < 3 || pl->vert_count > MAX_PLATFORM_VERTS ||
            !isfinite(pl->bottom_z) || !isfinite(pl->top_z)) {
            return 0;
        }
        for (int32_t v = 0; v < pl->vert_count; v++) {
            if (!isfinite(pl->verts[v].x) || !isfinite(pl->verts[v].y)) return 0;
        }
    }
    for (int32_t i = 0; i < map->patch_count; i++) {
        const SurfacePatch *sp = &map->patches[i];
        if (sp->sector_id < 0 || sp->sector_id >= map->sector_count ||
            (sp->surface != PATCH_SURFACE_FLOOR && sp->surface != PATCH_SURFACE_CEILING) ||
            sp->vert_count < 3 || sp->vert_count > MAX_PATCH_VERTS) {
            return 0;
        }
        for (int32_t v = 0; v < sp->vert_count; v++) {
            if (!isfinite(sp->verts[v].x) || !isfinite(sp->verts[v].y)) return 0;
        }
    }
    return 1;
}

void map_bind_portals(Map *map) {
    if (!map) return;

    for (int32_t i = 0; i < map->wall_count; i++) {
        map->walls[i].next_sector = -1;
        map->walls[i].next_wall = -1;
    }

    for (int32_t i = 0; i < map->portal_count; i++) {
        const Portal *p = &map->portals[i];
        if (p->wall_a >= 0 && p->wall_a < map->wall_count &&
            p->sector_b >= 0 && p->sector_b < map->sector_count) {
            map->walls[p->wall_a].next_sector = p->sector_b;
            map->walls[p->wall_a].next_wall = p->wall_b;
        }
        if (p->wall_b >= 0 && p->wall_b < map->wall_count &&
            p->sector_a >= 0 && p->sector_a < map->sector_count) {
            map->walls[p->wall_b].next_sector = p->sector_a;
            map->walls[p->wall_b].next_wall = p->wall_a;
        }
    }
}

int map_save(const char *path, const Map *map) {
    if (!path || !map || !map_validate(map)) return 0;

    size_t path_len = strlen(path);
    char *temp_path = (char *)malloc(path_len + 5);
    if (!temp_path) return 0;
    snprintf(temp_path, path_len + 5, "%s.tmp", path);

    FILE *f = fopen(temp_path, "w");
    if (!f) {
        free(temp_path);
        return 0;
    }

    fprintf(f, "%s %u\n", MAP_MAGIC, MAP_VERSION);
    fprintf(f, "COUNTS %d %d %d %d %d %d\n\n",
            map->vertex_count, map->wall_count, map->sector_count,
            map->portal_count, map->entity_count, map->platform_count);

    for (int32_t i = 0; i < map->vertex_count; i++) {
        fprintf(f, "V %.4f %.4f\n", map->vertices[i].x, map->vertices[i].y);
    }
    fprintf(f, "\n");

    for (int32_t i = 0; i < map->wall_count; i++) {
        const Wall *w = &map->walls[i];
        fprintf(f, "W %d %d %d %d %d %d %d %.4f %.4f %.4f %.4f %u\n",
                w->v0, w->v1, w->next_sector, w->next_wall,
                w->middle_tex, w->upper_tex, w->lower_tex,
                w->uv_offset_x, w->uv_offset_y, w->uv_scale_x, w->uv_scale_y, w->flags);
    }
    fprintf(f, "\n");

    for (int32_t i = 0; i < map->sector_count; i++) {
        const Sector *s = &map->sectors[i];
        fprintf(f, "S %d %d %.4f %.4f %.4f %.4f %d %d %.4f %.4f %.4f %.4f %.4f %u %u %d %d %.4f %.4f %u 0 %.4f %.4f %.4f %.4f %d %d\n",
                s->first_wall, s->wall_count, s->floor_z, s->ceiling_z,
                s->floor_slope, s->ceiling_slope, s->floor_tex, s->ceiling_tex,
                s->floor_tex_angle, s->ceiling_tex_angle,
                s->floor_scroll_x, s->floor_scroll_y, s->floor_spin_speed,
                s->light_level, s->flags,
                s->floor_portal_sector, s->ceiling_portal_sector,
                s->floor_slope_angle, s->ceiling_slope_angle,
                (unsigned int)s->tag, s->ceiling_spin_speed,
                s->ceiling_scroll_x, s->ceiling_scroll_y, s->tag_param,
                s->special, s->edit_layer);
    }
    fprintf(f, "\n");

    for (int32_t i = 0; i < map->portal_count; i++) {
        const Portal *p = &map->portals[i];
        fprintf(f, "P %d %d %d %d %u\n",
                p->sector_a, p->wall_a, p->sector_b, p->wall_b, p->flags);
    }
    fprintf(f, "\n");

    for (int32_t i = 0; i < map->entity_count; i++) {
        const Entity *e = &map->entities[i];
        fprintf(f, "E %.4f %.4f %.4f %.4f %d %u %u %u\n",
                e->x, e->y, e->z, e->angle,
                e->sector_id, e->type_id, e->flags, e->tag);
    }
    fprintf(f, "\n");

    for (int32_t i = 0; i < map->platform_count; i++) {
        const Platform *pl = &map->platforms[i];
        fprintf(f, "B %d %d %.4f %.4f %d %d %u",
                pl->sector_id, pl->vert_count, pl->bottom_z, pl->top_z,
                pl->top_tex, pl->bottom_tex, pl->flags);
        for (int32_t v = 0; v < pl->vert_count; v++) {
            fprintf(f, " %d", pl->side_tex[v]);
        }
        for (int32_t v = 0; v < pl->vert_count; v++) {
            fprintf(f, " %.4f %.4f", pl->verts[v].x, pl->verts[v].y);
        }
        fprintf(f, "\n");
    }

    if (map->patch_count > 0 && map->patches) {
        fprintf(f, "\nPATCHES %d\n", map->patch_count);
        for (int32_t i = 0; i < map->patch_count; i++) {
            const SurfacePatch *sp = &map->patches[i];
            fprintf(f, "D %d %d %d %d %u",
                    sp->sector_id, sp->surface, sp->tex_id, sp->vert_count, sp->flags);
            for (int32_t v = 0; v < sp->vert_count; v++) {
                fprintf(f, " %.4f %.4f", sp->verts[v].x, sp->verts[v].y);
            }
            fprintf(f, "\n");
        }
    }

    int ok = ferror(f) == 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && !MoveFileExA(temp_path, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ok = 0;
    }
    if (!ok) remove(temp_path);
    free(temp_path);
    return ok;
}

int map_load(const char *path, Map *map) {
    if (!path || !map) return 0;

    FILE *f = fopen(path, "r");
    if (!f) return 0;

    Map loaded = {0};

    if (fscanf(f, "%4s %u", loaded.magic, &loaded.version) != 2 ||
        strcmp(loaded.magic, MAP_MAGIC) != 0 ||
        (loaded.version != 2 && loaded.version != 3 && loaded.version != 4)) goto fail;

    if (fscanf(f, " COUNTS %d %d %d %d %d %d",
               &loaded.vertex_count, &loaded.wall_count, &loaded.sector_count,
               &loaded.portal_count, &loaded.entity_count, &loaded.platform_count) != 6 ||
        loaded.vertex_count < 0 || loaded.vertex_count > MAP_MAX_VERTICES ||
        loaded.wall_count < 0 || loaded.wall_count > MAP_MAX_WALLS ||
        loaded.sector_count < 0 || loaded.sector_count > MAP_MAX_SECTORS ||
        loaded.portal_count < 0 || loaded.portal_count > MAP_MAX_PORTALS ||
        loaded.entity_count < 0 || loaded.entity_count > MAP_MAX_ENTITIES ||
        loaded.platform_count < 0 || loaded.platform_count > MAP_MAX_PLATFORMS) goto fail;

    if (loaded.vertex_count > 0) {
        loaded.vertices = (Vec2 *)calloc((size_t)loaded.vertex_count, sizeof(Vec2));
        if (!loaded.vertices) goto fail;
    }
    if (loaded.wall_count > 0) {
        loaded.walls = (Wall *)calloc((size_t)loaded.wall_count, sizeof(Wall));
        if (!loaded.walls) goto fail;
    }
    if (loaded.sector_count > 0) {
        loaded.sectors = (Sector *)calloc((size_t)loaded.sector_count, sizeof(Sector));
        if (!loaded.sectors) goto fail;
    }
    if (loaded.portal_count > 0) {
        loaded.portals = (Portal *)calloc((size_t)loaded.portal_count, sizeof(Portal));
        if (!loaded.portals) goto fail;
    }
    if (loaded.entity_count > 0) {
        loaded.entities = (Entity *)calloc((size_t)loaded.entity_count, sizeof(Entity));
        if (!loaded.entities) goto fail;
    }
    if (loaded.platform_count > 0) {
        loaded.platforms = (Platform *)calloc((size_t)loaded.platform_count, sizeof(Platform));
        if (!loaded.platforms) goto fail;
    }

    for (int32_t i = 0; i < loaded.vertex_count; i++) {
        if (fscanf(f, " V %f %f", &loaded.vertices[i].x, &loaded.vertices[i].y) != 2) goto fail;
    }

    for (int32_t i = 0; i < loaded.wall_count; i++) {
        Wall *w = &loaded.walls[i];
        if (fscanf(f, " W %d %d %d %d %d %d %d %f %f %f %f %u",
                   &w->v0, &w->v1, &w->next_sector, &w->next_wall,
                   &w->middle_tex, &w->upper_tex, &w->lower_tex,
                   &w->uv_offset_x, &w->uv_offset_y, &w->uv_scale_x, &w->uv_scale_y, &w->flags) != 12) goto fail;
    }

    for (int32_t i = 0; i < loaded.sector_count; i++) {
        Sector *s = &loaded.sectors[i];
        unsigned int light = 0, flags = 0, tag = 0, dummy_u = 0;
        int parsed = fscanf(f, " S %d %d %f %f %f %f %d %d %f %f %f %f %f %u %u %d %d %f %f %u %u",
                   &s->first_wall, &s->wall_count, &s->floor_z, &s->ceiling_z,
                   &s->floor_slope, &s->ceiling_slope, &s->floor_tex, &s->ceiling_tex,
                   &s->floor_tex_angle, &s->ceiling_tex_angle,
                   &s->floor_scroll_x, &s->floor_scroll_y, &s->floor_spin_speed,
                   &light, &flags,
                   &s->floor_portal_sector, &s->ceiling_portal_sector,
                   &s->floor_slope_angle, &s->ceiling_slope_angle,
                   &tag, &dummy_u);
        if (parsed != 21) goto fail;
        s->light_level = (uint8_t)light;
        s->flags = flags;
        s->tag = (uint16_t)tag;
        s->edit_layer = (int32_t)roundf(s->floor_z / ROOM_LAYER_HEIGHT);
        if (loaded.version >= 4) {
            if (fscanf(f, " %f %f %f %f %d %d",
                       &s->ceiling_spin_speed, &s->ceiling_scroll_x, &s->ceiling_scroll_y,
                       &s->tag_param, &s->special, &s->edit_layer) != 6) goto fail;
        }
    }

    for (int32_t i = 0; i < loaded.portal_count; i++) {
        Portal *p = &loaded.portals[i];
        if (fscanf(f, " P %d %d %d %d %u",
                   &p->sector_a, &p->wall_a, &p->sector_b, &p->wall_b, &p->flags) != 5) goto fail;
    }

    for (int32_t i = 0; i < loaded.entity_count; i++) {
        Entity *e = &loaded.entities[i];
        unsigned int type_id = 0, flags = 0, tag = 0;
        if (fscanf(f, " E %f %f %f %f %d %u %u %u",
                   &e->x, &e->y, &e->z, &e->angle,
                   &e->sector_id, &type_id, &flags, &tag) != 8) goto fail;
        e->type_id = (uint16_t)type_id;
        e->flags = (uint16_t)flags;
        e->tag = (uint16_t)tag;
    }

    for (int32_t i = 0; i < loaded.platform_count; i++) {
        Platform *pl = &loaded.platforms[i];
        if (loaded.version == 2) {
            int32_t legacy_side = 3;
            if (fscanf(f, " B %d %d %f %f %d %d %d %u",
                       &pl->sector_id, &pl->vert_count, &pl->bottom_z, &pl->top_z,
                       &legacy_side, &pl->top_tex, &pl->bottom_tex, &pl->flags) != 8) goto fail;
            if (pl->vert_count < 3 || pl->vert_count > MAX_PLATFORM_VERTS) goto fail;
            for (int32_t v = 0; v < MAX_PLATFORM_VERTS; v++) pl->side_tex[v] = legacy_side;
        } else {
            if (fscanf(f, " B %d %d %f %f %d %d %u",
                       &pl->sector_id, &pl->vert_count, &pl->bottom_z, &pl->top_z,
                       &pl->top_tex, &pl->bottom_tex, &pl->flags) != 7) goto fail;
            if (pl->vert_count < 3 || pl->vert_count > MAX_PLATFORM_VERTS) goto fail;
            for (int32_t v = 0; v < pl->vert_count; v++) {
                if (fscanf(f, " %d", &pl->side_tex[v]) != 1) goto fail;
            }
        }
        for (int32_t v = 0; v < pl->vert_count; v++) {
            if (fscanf(f, " %f %f", &pl->verts[v].x, &pl->verts[v].y) != 2) goto fail;
        }
    }

    int32_t p_cnt = 0;
    int patch_read = fscanf(f, " PATCHES %d", &p_cnt);
    if (patch_read == 1) {
        if (p_cnt < 0 || p_cnt > MAP_MAX_PATCHES) goto fail;
    } else if (patch_read != EOF) {
        goto fail;
    }
    if (p_cnt > 0) {
        loaded.patches = (SurfacePatch *)calloc((size_t)p_cnt, sizeof(SurfacePatch));
        if (!loaded.patches) goto fail;
        loaded.patch_count = p_cnt;
        for (int32_t i = 0; i < p_cnt; i++) {
            SurfacePatch *sp = &loaded.patches[i];
            if (fscanf(f, " D %d %d %d %d %u",
                       &sp->sector_id, &sp->surface, &sp->tex_id, &sp->vert_count, &sp->flags) != 5) goto fail;
            if (sp->vert_count < 3 || sp->vert_count > MAX_PATCH_VERTS) goto fail;
            for (int32_t v = 0; v < sp->vert_count; v++) {
                if (fscanf(f, " %f %f", &sp->verts[v].x, &sp->verts[v].y) != 2) goto fail;
            }
        }
    }

    if (!map_validate(&loaded)) goto fail;
    if (fclose(f) != 0) {
        map_free(&loaded);
        return 0;
    }
    map_bind_portals(&loaded);
    map_free(map);
    *map = loaded;
    return 1;

fail:
    fclose(f);
    map_free(&loaded);
    return 0;
}

void map_free(Map *map) {
    if (!map) return;
    free(map->vertices);
    free(map->walls);
    free(map->sectors);
    free(map->portals);
    free(map->entities);
    free(map->platforms);
    free(map->patches);
    memset(map, 0, sizeof(Map));
}
