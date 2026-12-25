#ifndef CORE_TYPES_H
#define CORE_TYPES_H

#include <stdint.h>
#include "config.h"

#define MAP_MAGIC "MAP1"
#define MAP_VERSION 4
#define ROOM_LAYER_HEIGHT 4.0f

#define TEX_MASK (TEX_W - 1)
#define MAX_PLATFORM_VERTS 8
#define MAX_PATCH_VERTS    8

// Sector flags
#define SECTOR_FLAG_NO_CEILING  (1u << 1)
#define SECTOR_FLAG_BIG_FLOOR   (1u << 2)
#define SECTOR_FLAG_BIG_CEILING (1u << 3)

// Wall / Platform / Patch flags
#define WALL_FLAG_STRETCH_TEX   (1u << 0)
#define PLAT_FLAG_BIG_TEX       (1u << 0)
#define PATCH_FLAG_BIG_TEX      (1u << 0)

#define PATCH_SURFACE_FLOOR     0
#define PATCH_SURFACE_CEILING   1

// Entity types
#define ENTITY_TYPE_PLAYER_START  1
#define ENTITY_TYPE_LIGHT_STATIC  2
#define ENTITY_TYPE_LIGHT_FLICKER 3
#define ENTITY_TYPE_DECAL         4

typedef struct {
    uint8_t b;
    uint8_t g;
    uint8_t r;
    uint8_t a;
} Pixel;

typedef struct {
    uint32_t *pixels;
    int width;
    int height;
    int width_shift;
} Texture;

typedef struct {
    float x;
    float y;
} Vec2;

typedef struct {
    int32_t v0;
    int32_t v1;
    int32_t next_sector;
    int32_t next_wall;
    int32_t middle_tex;
    int32_t upper_tex;
    int32_t lower_tex;
    float uv_offset_x;
    float uv_offset_y;
    float uv_scale_x;
    float uv_scale_y;
    uint32_t flags;
} Wall;

typedef struct {
    int32_t first_wall;
    int32_t wall_count;
    int32_t edit_layer;
    float floor_z;
    float ceiling_z;
    float floor_slope;
    float ceiling_slope;
    float floor_slope_angle;
    float ceiling_slope_angle;
    int32_t floor_tex;
    int32_t ceiling_tex;
    float floor_tex_angle;
    float ceiling_tex_angle;
    float floor_spin_speed;
    float ceiling_spin_speed;
    float floor_scroll_x;
    float floor_scroll_y;
    float ceiling_scroll_x;
    float ceiling_scroll_y;
    uint8_t light_level;
    uint32_t flags;
    int32_t floor_portal_sector;
    int32_t ceiling_portal_sector;
    float tag_param;
    int32_t tag;
    int32_t special;
} Sector;

typedef struct {
    int32_t sector_a;
    int32_t wall_a;
    int32_t sector_b;
    int32_t wall_b;
    uint32_t flags;
} Portal;

typedef struct {
    float x;
    float y;
    float z;
    float angle;
    int32_t sector_id;
    int32_t type_id;
    uint16_t flags;
    uint16_t tag;
} Entity;

typedef struct {
    int32_t sector_id;
    int32_t vert_count;
    float bottom_z;
    float top_z;
    int32_t top_tex;
    int32_t bottom_tex;
    uint32_t flags;
    int32_t side_tex[MAX_PLATFORM_VERTS];
    Vec2 verts[MAX_PLATFORM_VERTS];
} Platform;

typedef struct {
    int32_t sector_id;
    int32_t surface; // PATCH_SURFACE_FLOOR or PATCH_SURFACE_CEILING
    int32_t tex_id;
    int32_t vert_count;
    uint32_t flags;
    Vec2 verts[MAX_PATCH_VERTS];
} SurfacePatch;

typedef struct {
    char magic[8];
    uint32_t version;

    Vec2 *vertices;
    int32_t vertex_count;

    Wall *walls;
    int32_t wall_count;

    Sector *sectors;
    int32_t sector_count;

    Portal *portals;
    int32_t portal_count;

    Entity *entities;
    int32_t entity_count;

    Platform *platforms;
    int32_t platform_count;

    SurfacePatch *patches;
    int32_t patch_count;
} Map;

#endif // CORE_TYPES_H
