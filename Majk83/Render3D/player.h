#ifndef CORE_PLAYER_H
#define CORE_PLAYER_H

#include <stdint.h>
#include <math.h>
#include "types.h"

#define ENTITY_TYPE_PLAYER_START 1

#define PLAYER_EYE_HEIGHT      1.65f
#define PLAYER_CROUCH_HEIGHT   0.90f
#define PLAYER_RADIUS          0.35f
#define PLAYER_MOVE_SPEED      6.00f
#define PLAYER_SPRINT_SPEED   10.00f
#define PLAYER_TURN_SPEED      2.50f
#define PLAYER_GRAVITY        18.00f
#define PLAYER_JUMP_VELOCITY   6.50f
#define PLAYER_MOUSE_SENS      0.0022f
#define PLAYER_PITCH_SENS      1.15f
#define PLAYER_MAX_PITCH       1100.0f 
#define PLAYER_MAX_STEP_UP     0.60f

#define PLAYER_MAX_CHECK_SECTORS 32

typedef struct {
    float forward;
    float strafe;
    float turn_delta;
    float pitch_delta;
    int sprint;
    int jump;
    int crouch;
    int center_pitch;
} PlayerInput;

typedef struct {
    float x;
    float y;
    float z;
    float eye_z;
    float angle;
    float pitch;

    float vel_x;
    float vel_y;
    float vel_z;

    int32_t current_sector;
    float radius;
    float height;
    int is_grounded;
    int is_crouching;

    int32_t health;
    int32_t max_health;
    int32_t armor;
} Player;

static inline float player_eval_floor_z(const Map *m, int32_t sec_id, float x, float y) {
    if (!m || sec_id < 0 || sec_id >= m->sector_count) return 0.0f;
    const Sector *sec = m->sectors + sec_id;
    if (fabsf(sec->floor_slope) < 1e-6f || sec->wall_count <= 0) return sec->floor_z;
    Vec2 ref = m->vertices[m->walls[sec->first_wall].v0];
    float proj = (x - ref.x) * cosf(sec->floor_slope_angle) + (y - ref.y) * sinf(sec->floor_slope_angle);
    return sec->floor_z + proj * sec->floor_slope;
}

static inline float player_eval_ceil_z(const Map *m, int32_t sec_id, float x, float y) {
    if (!m || sec_id < 0 || sec_id >= m->sector_count) return 1e30f;
    const Sector *sec = m->sectors + sec_id;
    if (sec->flags & SECTOR_FLAG_NO_CEILING) return 1e30f;
    if (fabsf(sec->ceiling_slope) < 1e-6f || sec->wall_count <= 0) return sec->ceiling_z;
    Vec2 ref = m->vertices[m->walls[sec->first_wall].v0];
    float proj = (x - ref.x) * cosf(sec->ceiling_slope_angle) + (y - ref.y) * sinf(sec->ceiling_slope_angle);
    return sec->ceiling_z + proj * sec->ceiling_slope;
}

static inline void player_init_from_entity(Player *p, const Entity *spawn) {
    if (!p) return;

    p->x = spawn ? spawn->x : 0.0f;
    p->y = spawn ? spawn->y : 0.0f;
    p->z = spawn ? spawn->z : 0.0f;
    p->eye_z = p->z + PLAYER_EYE_HEIGHT;
    p->angle = spawn ? spawn->angle : 0.0f;
    p->pitch = 0.0f;

    p->vel_x = 0.0f;
    p->vel_y = 0.0f;
    p->vel_z = 0.0f;

    p->current_sector = spawn ? spawn->sector_id : -1;
    p->radius = PLAYER_RADIUS;
    p->height = PLAYER_EYE_HEIGHT;
    p->is_grounded = 1;
    p->is_crouching = 0;

    p->health = 100;
    p->max_health = 100;
    p->armor = 0;
}

static inline int player_point_in_poly(const Vec2 *verts, int count, float tx, float ty) {
    int inside = 0;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        Vec2 a = verts[j], b = verts[i];
        if (((a.y > ty) != (b.y > ty)) &&
            (tx < (b.x - a.x) * (ty - a.y) / (b.y - a.y + 1e-6f) + a.x)) {
            inside = !inside;
        }
    }
    return inside;
}

static inline int player_overlaps_platform_xy(const Platform *plat, float x, float y, float r) {
    float tx = x + 0.00013f;
    float ty = y + 0.00017f;
    return player_point_in_poly(plat->verts, plat->vert_count, tx, ty) ||
           player_point_in_poly(plat->verts, plat->vert_count, tx + r, ty) ||
           player_point_in_poly(plat->verts, plat->vert_count, tx - r, ty) ||
           player_point_in_poly(plat->verts, plat->vert_count, tx, ty + r) ||
           player_point_in_poly(plat->verts, plat->vert_count, tx, ty - r);
}

static inline int player_point_in_sector(const Map *m, int32_t s, float tx, float ty) {
    if (s < 0 || s >= m->sector_count) return 0;
    const Sector *sec = m->sectors + s;
    int inside = 0;
    for (int32_t i = 0; i < sec->wall_count; i++) {
        const Wall *w = m->walls + (sec->first_wall + i);
        Vec2 a = m->vertices[w->v0];
        Vec2 b = m->vertices[w->v1];
        if (((a.y > ty) != (b.y > ty)) &&
            (tx < (b.x - a.x) * (ty - a.y) / (b.y - a.y + 1e-5f) + a.x)) {
            inside = !inside;
        }
    }
    return inside;
}

static inline int player_can_pass_portal(const Player *p, const Map *m, int32_t next_sector, float tx, float ty) {
    if (next_sector < 0 || next_sector >= m->sector_count) return 0;
    float target_floor = player_eval_floor_z(m, next_sector, tx, ty);
    float target_ceil  = player_eval_ceil_z(m, next_sector, tx, ty);

    if ((target_floor - p->z) > PLAYER_MAX_STEP_UP) return 0;

    float effective_floor = (target_floor > p->z) ? target_floor : p->z;
    if ((effective_floor + p->height) > target_ceil) return 0;

    return 1;
}

static inline int32_t player_find_sector_at(const Player *p, const Map *m, float px, float py, int32_t hint_sector) {
    float tx = px + 0.00013f;
    float ty = py + 0.00017f;

    if (hint_sector >= 0 && hint_sector < m->sector_count) {
        const Sector *cur = m->sectors + hint_sector;
        for (int32_t i = 0; i < cur->wall_count; i++) {
            int32_t ns = m->walls[cur->first_wall + i].next_sector;
            if (ns >= 0 && ns != hint_sector && player_can_pass_portal(p, m, ns, px, py)) {
                if (player_point_in_sector(m, ns, tx, ty)) return ns;
            }
        }
        if (player_point_in_sector(m, hint_sector, tx, ty)) return hint_sector;
    }

    for (int32_t s = m->sector_count - 1; s >= 0; s--) {
        if (player_point_in_sector(m, s, tx, ty)) {
            if (s == hint_sector || player_can_pass_portal(p, m, s, px, py)) return s;
        }
    }
    return hint_sector;
}

static inline float player_closest_point_on_seg(
    float px, float py, Vec2 a, Vec2 b, float *out_cx, float *out_cy, float *out_t
) {
    float abx = b.x - a.x, aby = b.y - a.y;
    float len_sq = abx * abx + aby * aby;
    float t = (len_sq > 1e-5f) ? (((px - a.x) * abx + (py - a.y) * aby) / len_sq) : 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    if (out_t) *out_t = t;
    float cx = a.x + t * abx;
    float cy = a.y + t * aby;
    if (out_cx) *out_cx = cx;
    if (out_cy) *out_cy = cy;

    float dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy;
}

static inline void player_push_from_segment(
    float radius, Vec2 a, Vec2 b, float prev_x, float prev_y, float *io_x, float *io_y
) {
    float cx, cy, t;
    float dist_sq = player_closest_point_on_seg(*io_x, *io_y, a, b, &cx, &cy, &t);
    if (dist_sq >= radius * radius) return;

    float abx = b.x - a.x, aby = b.y - a.y;
    float wall_len = sqrtf(abx * abx + aby * aby);

    if (t > 0.0f && t < 1.0f && wall_len > 1e-4f) {
        float nx = -aby / wall_len;
        float ny =  abx / wall_len;
        if ((prev_x - a.x) * nx + (prev_y - a.y) * ny < 0.0f) {
            nx = -nx;
            ny = -ny;
        }
        float push = radius - ((*io_x - a.x) * nx + (*io_y - a.y) * ny);
        if (push > 0.0f) {
            *io_x += nx * push;
            *io_y += ny * push;
        }
    } else {
        float dist = sqrtf(dist_sq);
        if (dist > 1e-4f) {
            float overlap = radius - dist;
            *io_x += ((*io_x - cx) / dist) * overlap;
            *io_y += ((*io_y - cy) / dist) * overlap;
        }
    }
}

static inline void player_resolve_collisions(
    Player *p, const Map *m, float prev_x, float prev_y, float *io_x, float *io_y
) {
    if (p->current_sector < 0 || p->current_sector >= m->sector_count) return;

    for (int iter = 0; iter < 3; iter++) {
        int32_t queue[PLAYER_MAX_CHECK_SECTORS];
        int head = 0, tail = 0;
        queue[tail++] = p->current_sector;

        while (head < tail) {
            int32_t sec_id = queue[head++];
            const Sector *sec = m->sectors + sec_id;

            for (int32_t i = 0; i < sec->wall_count; i++) {
                const Wall *w = m->walls + (sec->first_wall + i);
                Vec2 a = m->vertices[w->v0];
                Vec2 b = m->vertices[w->v1];

                float cx, cy;
                float dist_sq = player_closest_point_on_seg(*io_x, *io_y, a, b, &cx, &cy, NULL);
                if (!player_can_pass_portal(p, m, w->next_sector, cx, cy)) {
                    player_push_from_segment(p->radius, a, b, prev_x, prev_y, io_x, io_y);
                } else if (tail < PLAYER_MAX_CHECK_SECTORS && dist_sq < p->radius * p->radius) {
                    int seen = 0;
                    for (int q = 0; q < tail; q++) {
                        if (queue[q] == w->next_sector) { seen = 1; break; }
                    }
                    if (!seen) queue[tail++] = w->next_sector;
                }
            }
        }

        for (int32_t b_idx = 0; b_idx < m->platform_count; b_idx++) {
            const Platform *plat = &m->platforms[b_idx];
            if ((p->z + p->height) <= plat->bottom_z + 0.01f) continue;
            if (p->z >= plat->top_z - PLAYER_MAX_STEP_UP) continue;

            for (int i = 0; i < plat->vert_count; i++) {
                Vec2 a = plat->verts[i];
                Vec2 b = plat->verts[(i + 1) % plat->vert_count];
                player_push_from_segment(p->radius, a, b, prev_x, prev_y, io_x, io_y);
            }
        }
    }
}

static inline float player_compute_ceiling(const Player *p, const Map *m) {
    float ceil_z = player_eval_ceil_z(m, p->current_sector, p->x, p->y);
    float r_head = p->radius * 0.7f;

    for (int32_t i = 0; i < m->platform_count; i++) {
        const Platform *plat = &m->platforms[i];
        if ((p->z + p->height) <= plat->bottom_z + 0.05f && plat->bottom_z < ceil_z) {
            if (player_overlaps_platform_xy(plat, p->x, p->y, r_head)) {
                ceil_z = plat->bottom_z;
            }
        }
    }
    return ceil_z;
}

static inline void player_update(Player *p, const Map *m, const PlayerInput *in, float dt) {
    if (!p || !m || !in) return;

    p->angle += in->turn_delta;
    if (in->center_pitch) {
        p->pitch = 0.0f;
    } else {
        p->pitch += in->pitch_delta;
        if (p->pitch > PLAYER_MAX_PITCH) p->pitch = PLAYER_MAX_PITCH;
        if (-PLAYER_MAX_PITCH > p->pitch) p->pitch = -PLAYER_MAX_PITCH;
    }

    if (p->current_sector < 0 || p->current_sector >= m->sector_count) {
        p->current_sector = player_find_sector_at(p, m, p->x, p->y, -1);
        if (p->current_sector < 0) return;
    }

    float head_ceil = player_compute_ceiling(p, m);
    if (in->crouch) {
        p->is_crouching = 1;
        p->height = PLAYER_CROUCH_HEIGHT;
    } else if (p->is_crouching && (p->z + PLAYER_EYE_HEIGHT) <= head_ceil) {
        p->is_crouching = 0;
        p->height = PLAYER_EYE_HEIGHT;
    }

    if (in->jump && p->is_grounded && !p->is_crouching) {
        p->vel_z = PLAYER_JUMP_VELOCITY;
        p->is_grounded = 0;
    }

    float speed = in->sprint ? PLAYER_SPRINT_SPEED : PLAYER_MOVE_SPEED;
    if (p->is_crouching) speed *= 0.55f;

    float cos_a = cosf(p->angle);
    float sin_a = sinf(p->angle);
    float forward = in->forward;
    float strafe = in->strafe;
    float input_len_sq = forward * forward + strafe * strafe;
    if (input_len_sq > 1.0f) {
        float inv_len = 1.0f / sqrtf(input_len_sq);
        forward *= inv_len;
        strafe *= inv_len;
    }
    float move_dx = (cos_a * forward - sin_a * strafe) * speed * dt;
    float move_dy = (sin_a * forward + cos_a * strafe) * speed * dt;

    float move_len = sqrtf(move_dx * move_dx + move_dy * move_dy);
    int steps = (int)ceilf(move_len / 0.08f);
    if (steps < 1) steps = 1;
    if (steps > 16) steps = 16;

    float step_dx = move_dx / (float)steps;
    float step_dy = move_dy / (float)steps;
    float sub_dt = dt / (float)steps;

    for (int s = 0; s < steps; s++) {
        p->vel_z -= PLAYER_GRAVITY * sub_dt;
        p->z += p->vel_z * sub_dt;

        float prev_x = p->x, prev_y = p->y;
        float next_x = prev_x + step_dx;
        float next_y = prev_y + step_dy;

        player_resolve_collisions(p, m, prev_x, prev_y, &next_x, &next_y);

        p->x = next_x;
        p->y = next_y;
        p->current_sector = player_find_sector_at(p, m, p->x, p->y, p->current_sector);

        head_ceil = player_compute_ceiling(p, m);
        if ((p->z + p->height) > head_ceil) {
            p->z = head_ceil - p->height;
            if (p->vel_z > 0.0f) p->vel_z = 0.0f;
        }

        float support_z = player_eval_floor_z(m, p->current_sector, p->x, p->y);
        float r_foot = p->radius * 0.7f;

        for (int32_t i = 0; i < m->platform_count; i++) {
            const Platform *plat = &m->platforms[i];
            if (p->z >= plat->top_z - PLAYER_MAX_STEP_UP && plat->top_z > support_z) {
                if (player_overlaps_platform_xy(plat, p->x, p->y, r_foot)) {
                    support_z = plat->top_z;
                }
            }
        }

        if (support_z >= p->z) {
            p->z = support_z;
            p->vel_z = 0.0f;
            p->is_grounded = 1;
        } else {
            p->is_grounded = 0;
        }
    }

    float target_eye = p->z + p->height;
    float blend = 1.0f - expf(-25.0f * dt);
    p->eye_z += (target_eye - p->eye_z) * blend;
}

#endif // CORE_PLAYER_H

