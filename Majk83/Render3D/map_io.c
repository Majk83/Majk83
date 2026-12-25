#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "map.h"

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
    if (!path || !map) return 0;

    FILE *f = fopen(path, "w");
    if (!f) return 0;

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
        fprintf(f, "S %d %d %.4f %.4f %.4f %.4f %d %d %.4f %.4f %.4f %.4f %.4f %u %u %d %d %.4f %.4f %u 0\n",
                s->first_wall, s->wall_count, s->floor_z, s->ceiling_z,
                s->floor_slope, s->ceiling_slope, s->floor_tex, s->ceiling_tex,
                s->floor_tex_angle, s->ceiling_tex_angle,
                s->floor_scroll_x, s->floor_scroll_y, s->floor_spin_speed,
                s->light_level, s->flags,
                s->floor_portal_sector, s->ceiling_portal_sector,
                s->floor_slope_angle, s->ceiling_slope_angle,
                s->tag);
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

    fclose(f);
    return 1;
}

int map_load(const char *path, Map *map) {
    if (!path || !map) return 0;

    FILE *f = fopen(path, "r");
    if (!f) return 0;

    map_free(map);

    if (fscanf(f, "%4s %u", map->magic, &map->version) != 2 ||
        strcmp(map->magic, MAP_MAGIC) != 0 || (map->version != 2 && map->version != 3)) {
        fclose(f);
        return 0;
    }

    if (fscanf(f, " COUNTS %d %d %d %d %d %d",
               &map->vertex_count, &map->wall_count, &map->sector_count,
               &map->portal_count, &map->entity_count, &map->platform_count) != 6) {
        fclose(f);
        return 0;
    }

    if (map->vertex_count > 0) {
        map->vertices = (Vec2 *)calloc((size_t)map->vertex_count, sizeof(Vec2));
        if (!map->vertices) goto fail;
    }
    if (map->wall_count > 0) {
        map->walls = (Wall *)calloc((size_t)map->wall_count, sizeof(Wall));
        if (!map->walls) goto fail;
    }
    if (map->sector_count > 0) {
        map->sectors = (Sector *)calloc((size_t)map->sector_count, sizeof(Sector));
        if (!map->sectors) goto fail;
    }
    if (map->portal_count > 0) {
        map->portals = (Portal *)calloc((size_t)map->portal_count, sizeof(Portal));
        if (!map->portals) goto fail;
    }
    if (map->entity_count > 0) {
        map->entities = (Entity *)calloc((size_t)map->entity_count, sizeof(Entity));
        if (!map->entities) goto fail;
    }
    if (map->platform_count > 0) {
        map->platforms = (Platform *)calloc((size_t)map->platform_count, sizeof(Platform));
        if (!map->platforms) goto fail;
    }

    for (int32_t i = 0; i < map->vertex_count; i++) {
        if (fscanf(f, " V %f %f", &map->vertices[i].x, &map->vertices[i].y) != 2) goto fail;
    }

    for (int32_t i = 0; i < map->wall_count; i++) {
        Wall *w = &map->walls[i];
        if (fscanf(f, " W %d %d %d %d %d %d %d %f %f %f %f %u",
                   &w->v0, &w->v1, &w->next_sector, &w->next_wall,
                   &w->middle_tex, &w->upper_tex, &w->lower_tex,
                   &w->uv_offset_x, &w->uv_offset_y, &w->uv_scale_x, &w->uv_scale_y, &w->flags) != 12) goto fail;
    }

    for (int32_t i = 0; i < map->sector_count; i++) {
        Sector *s = &map->sectors[i];
        unsigned int light = 0, flags = 0, tag = 0, dummy_u = 0;
        if (fscanf(f, " S %d %d %f %f %f %f %d %d %f %f %f %f %f %u %u %d %d %f %f %u %u",
                   &s->first_wall, &s->wall_count, &s->floor_z, &s->ceiling_z,
                   &s->floor_slope, &s->ceiling_slope, &s->floor_tex, &s->ceiling_tex,
                   &s->floor_tex_angle, &s->ceiling_tex_angle,
                   &s->floor_scroll_x, &s->floor_scroll_y, &s->floor_spin_speed,
                   &light, &flags,
                   &s->floor_portal_sector, &s->ceiling_portal_sector,
                   &s->floor_slope_angle, &s->ceiling_slope_angle,
                   &tag, &dummy_u) != 21) goto fail;
        s->light_level = (uint8_t)light;
        s->flags = (uint16_t)flags;
        s->tag = (uint16_t)tag;
    }

    for (int32_t i = 0; i < map->portal_count; i++) {
        Portal *p = &map->portals[i];
        if (fscanf(f, " P %d %d %d %d %u",
                   &p->sector_a, &p->wall_a, &p->sector_b, &p->wall_b, &p->flags) != 5) goto fail;
    }

    for (int32_t i = 0; i < map->entity_count; i++) {
        Entity *e = &map->entities[i];
        unsigned int type_id = 0, flags = 0, tag = 0;
        if (fscanf(f, " E %f %f %f %f %d %u %u %u",
                   &e->x, &e->y, &e->z, &e->angle,
                   &e->sector_id, &type_id, &flags, &tag) != 8) goto fail;
        e->type_id = (uint16_t)type_id;
        e->flags = (uint16_t)flags;
        e->tag = (uint16_t)tag;
    }

    for (int32_t i = 0; i < map->platform_count; i++) {
        Platform *pl = &map->platforms[i];
        if (map->version == 2) {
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
    if (fscanf(f, " PATCHES %d", &p_cnt) == 1 && p_cnt > 0) {
        map->patches = (SurfacePatch *)calloc((size_t)p_cnt, sizeof(SurfacePatch));
        if (!map->patches) goto fail;
        map->patch_count = p_cnt;
        for (int32_t i = 0; i < p_cnt; i++) {
            SurfacePatch *sp = &map->patches[i];
            if (fscanf(f, " D %d %d %d %d %u",
                       &sp->sector_id, &sp->surface, &sp->tex_id, &sp->vert_count, &sp->flags) != 5) goto fail;
            if (sp->vert_count < 3 || sp->vert_count > MAX_PATCH_VERTS) goto fail;
            for (int32_t v = 0; v < sp->vert_count; v++) {
                if (fscanf(f, " %f %f", &sp->verts[v].x, &sp->verts[v].y) != 2) goto fail;
            }
        }
    }

    fclose(f);
    map_bind_portals(map);
    return 1;

fail:
    fclose(f);
    map_free(map);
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
