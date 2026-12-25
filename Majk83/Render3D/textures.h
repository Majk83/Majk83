#ifndef GAME_TEXTURES_H
#define GAME_TEXTURES_H

#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include "types.h"

#define TEX_W 64
#define TEX_H 64
#define TEX_SHIFT 6
#define MAX_TEXTURES 64

typedef struct {
    Texture list[MAX_TEXTURES];
    char names[MAX_TEXTURES][64];
    int32_t count;
    float anim_timer;
} TextureAtlas;

static inline uint32_t tex_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline int textures_load_bmp_resampled(const char *filepath, uint32_t *dst_pixels) {
    FILE *f = fopen(filepath, "rb");
    if (!f) return 0;

    uint8_t header[54];
    if (fread(header, 1, 54, f) != 54 || header[0] != 'B' || header[1] != 'M') {
        fclose(f);
        return 0;
    }

    uint32_t data_offset = *(uint32_t *)(header + 10);
    int32_t src_w = *(int32_t *)(header + 18);
    int32_t src_h = *(int32_t *)(header + 22);
    uint16_t bpp = *(uint16_t *)(header + 28);
    uint32_t compression = *(uint32_t *)(header + 30);

    int top_down = 0;
    if (0 > src_h) {
        top_down = 1;
        src_h = -src_h;
    }

    if (0 >= src_w || 0 >= src_h || (bpp != 24 && bpp != 32) || (compression != 0 && compression != 3)) {
        fclose(f);
        return 0;
    }

    int bytes_per_pixel = bpp / 8;
    int row_stride = ((src_w * bytes_per_pixel + 3) & ~3);
    uint8_t *raw = (uint8_t *)malloc((size_t)row_stride * (size_t)src_h);
    if (!raw) {
        fclose(f);
        return 0;
    }

    fseek(f, (long)data_offset, SEEK_SET);
    if (fread(raw, 1, (size_t)row_stride * (size_t)src_h, f) != (size_t)row_stride * (size_t)src_h) {
        free(raw);
        fclose(f);
        return 0;
    }
    fclose(f);

    for (int y = 0; TEX_H > y; y++) {
        int sy = (y * src_h) / TEX_H;
        if (!top_down) sy = (src_h - 1) - sy;
        const uint8_t *row_ptr = raw + (size_t)sy * (size_t)row_stride;

        for (int x = 0; TEX_W > x; x++) {
            int sx = (x * src_w) / TEX_W;
            const uint8_t *px = row_ptr + (size_t)sx * (size_t)bytes_per_pixel;
            uint8_t b = px[0];
            uint8_t g = px[1];
            uint8_t r = px[2];
            dst_pixels[y * TEX_W + x] = tex_rgb(r, g, b);
        }
    }

    free(raw);
    return 1;
}

static inline void textures_load_folder(TextureAtlas *atlas, const char *folder) {
    char pattern[MAX_PATH];
    snprintf(pattern, sizeof(pattern), "%s\\*.bmp", folder);

    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (atlas->count >= MAX_TEXTURES) break;

        char full_path[MAX_PATH];
        snprintf(full_path, sizeof(full_path), "%s\\%s", folder, fd.cFileName);

        uint32_t *buf = (uint32_t *)malloc((size_t)(TEX_W * TEX_H) * sizeof(uint32_t));
        if (buf && textures_load_bmp_resampled(full_path, buf)) {
            Texture *t = &atlas->list[atlas->count];
            t->pixels = buf;
            t->width = TEX_W;
            t->height = TEX_H;
            t->width_shift = TEX_SHIFT;
            snprintf(atlas->names[atlas->count], sizeof(atlas->names[atlas->count]), "%s", fd.cFileName);
            atlas->count++;
        } else {
            free(buf);
        }
    } while (FindNextFileA(hFind, &fd));

    FindClose(hFind);
}

static inline void textures_init(TextureAtlas *atlas) {
    if (!atlas) return;
    atlas->count = 8;
    atlas->anim_timer = 0.0f;

    const char *builtin_names[8] = {
        "Brick", "Stone Tile", "Ceiling Grid", "Steel",
        "Hazard", "Wood", "Moss Stone", "Light Panel"
    };

    for (int i = 0; 8 > i; i++) {
        atlas->list[i].pixels = (uint32_t *)malloc((size_t)(TEX_W * TEX_H) * sizeof(uint32_t));
        atlas->list[i].width = TEX_W;
        atlas->list[i].height = TEX_H;
        atlas->list[i].width_shift = TEX_SHIFT;
        snprintf(atlas->names[i], sizeof(atlas->names[i]), "%s", builtin_names[i]);
    }

    for (int y = 0; TEX_H > y; y++) {
        for (int x = 0; TEX_W > x; x++) {
            int idx = y * TEX_W + x;
            int hash = ((x * 73856093) ^ (y * 19349663)) & 31;

            // 0: Red Brick Wall
            {
                int row = y / 16;
                int offset = (row & 1) ? 16 : 0;
                int bx = (x + offset) % 32;
                int by = y % 16;
                if (bx == 0 || by == 0) {
                    atlas->list[0].pixels[idx] = tex_rgb(65, 60, 58);
                } else {
                    atlas->list[0].pixels[idx] = tex_rgb((uint8_t)(145 + hash / 2), (uint8_t)(52 + hash / 3), (uint8_t)(42 + hash / 4));
                }
            }

            // 1: Stone Floor Tiles
            {
                int border = (x == 0 || y == 0 || x == 32 || y == 32);
                int base = border ? 55 : (95 + (hash >> 1));
                atlas->list[1].pixels[idx] = tex_rgb((uint8_t)base, (uint8_t)(base + 3), (uint8_t)(base + 8));
            }

            // 2: Industrial Ceiling Grid
            {
                int grid = (x % 16 == 0 || y % 16 == 0);
                int panel = ((x / 16 + y / 16) & 1) ? 62 : 74;
                int c = grid ? 38 : (panel + (hash >> 2));
                atlas->list[2].pixels[idx] = tex_rgb((uint8_t)c, (uint8_t)(c + 4), (uint8_t)(c + 10));
            }

            // 3: Riveted Steel Wall
            {
                int edge = (x == 0 || x == 63 || y == 0 || y == 63);
                int rivet = ((x == 4 || x == 59) && (y % 16 == 8));
                int v = edge ? 50 : (rivet ? 175 : (105 + (hash >> 2)));
                atlas->list[3].pixels[idx] = tex_rgb((uint8_t)v, (uint8_t)(v + 6), (uint8_t)(v + 14));
            }

            // 4: Yellow/Black Hazard Stripe
            {
                int stripe = ((x + y) / 8) & 1;
                if (stripe) {
                    atlas->list[4].pixels[idx] = tex_rgb((uint8_t)(210 + (hash >> 2)), (uint8_t)(165 + (hash >> 2)), 25);
                } else {
                    atlas->list[4].pixels[idx] = tex_rgb((uint8_t)(32 + (hash >> 3)), (uint8_t)(32 + (hash >> 3)), (uint8_t)(36 + (hash >> 3)));
                }
            }

            // 5: Wood Planks
            {
                int plank_seam = (y % 16 == 0) || ((x + (y / 16) * 23) % 64 == 0);
                int grain = (int)(sinf((float)x * 0.25f + (float)(y % 16) * 0.7f) * 10.0f);
                if (plank_seam) {
                    atlas->list[5].pixels[idx] = tex_rgb(48, 30, 18);
                } else {
                    int r = 128 + grain + (hash >> 2);
                    int g = 82 + (grain >> 1) + (hash >> 3);
                    int b = 45 + (hash >> 3);
                    atlas->list[5].pixels[idx] = tex_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
                }
            }

            // 6: Mossy Cobblestone
            {
                int cell = ((x / 16) * 7 + (y / 16) * 13) & 3;
                int seam = (x % 16 == 0 || y % 16 == 0);
                if (seam) {
                    atlas->list[6].pixels[idx] = tex_rgb(35, 48, 32);
                } else if (cell == 1) {
                    atlas->list[6].pixels[idx] = tex_rgb((uint8_t)(58 + (hash >> 2)), (uint8_t)(112 + (hash >> 1)), (uint8_t)(54 + (hash >> 2)));
                } else {
                    int g = 88 + (hash >> 1);
                    atlas->list[6].pixels[idx] = tex_rgb((uint8_t)g, (uint8_t)(g + 6), (uint8_t)g);
                }
            }

            // 7: Tech Light Panel
            {
                int in_lamp = (x >= 16 && 48 > x && y >= 16 && 48 > y);
                if (in_lamp) {
                    atlas->list[7].pixels[idx] = tex_rgb(210, 235, 255);
                } else {
                    int v = 55 + (hash >> 2);
                    atlas->list[7].pixels[idx] = tex_rgb((uint8_t)v, (uint8_t)(v + 5), (uint8_t)(v + 12));
                }
            }
        }
    }

    textures_load_folder(atlas, "graph_assets");
}

static inline void textures_update(TextureAtlas *atlas, const Map *map, float dt) {
    (void)map;
    if (atlas) {
        atlas->anim_timer += dt;
    }
}

static inline const Texture *textures_get(const TextureAtlas *atlas, int32_t id) {
    if (!atlas || 0 >= atlas->count) return NULL;
    if (0 > id || id >= atlas->count) id = 0;
    return &atlas->list[id];
}

static inline void textures_free(TextureAtlas *atlas) {
    if (!atlas) return;
    for (int i = 0; atlas->count > i; i++) {
        free(atlas->list[i].pixels);
        atlas->list[i].pixels = NULL;
    }
    atlas->count = 0;
}

#endif // GAME_TEXTURES_H
