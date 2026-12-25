#ifndef GAME_INPUT_H
#define GAME_INPUT_H

#include <windows.h>
#include "player.h"

typedef struct {
    int mouse_locked;
} GameInputState;

static inline void game_input_set_mouse_lock(HWND hwnd, GameInputState *state, int lock) {
    state->mouse_locked = lock;
    if (lock) {
        ShowCursor(FALSE);
        RECT rc;
        GetClientRect(hwnd, &rc);
        POINT center = { (rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2 };
        ClientToScreen(hwnd, &center);
        SetCursorPos(center.x, center.y);
    } else {
        ShowCursor(TRUE);
    }
}

static inline void game_input_poll(HWND hwnd, GameInputState *state, PlayerInput *out, float dt) {
    out->forward = 0.0f;
    out->strafe = 0.0f;
    out->turn_delta = 0.0f;
    out->pitch_delta = 0.0f;
    out->sprint = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 1 : 0;
    out->jump = (GetAsyncKeyState(VK_SPACE) & 0x8000) ? 1 : 0;
    out->crouch = ((GetAsyncKeyState(VK_CONTROL) & 0x8000) || (GetAsyncKeyState('C') & 0x8000)) ? 1 : 0;
    out->center_pitch = (GetAsyncKeyState(VK_HOME) & 0x8000) ? 1 : 0;

    // Movement (WASD)
    if (GetAsyncKeyState('W') & 0x8000) out->forward += 1.0f;
    if (GetAsyncKeyState('S') & 0x8000) out->forward -= 1.0f;
    if (GetAsyncKeyState('D') & 0x8000) out->strafe += 1.0f;
    if (GetAsyncKeyState('A') & 0x8000) out->strafe -= 1.0f;

    // Keyboard turn & pitch (Arrows + PageUp/PageDown)
    if (GetAsyncKeyState(VK_LEFT) & 0x8000)  out->turn_delta -= PLAYER_TURN_SPEED * dt;
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) out->turn_delta += PLAYER_TURN_SPEED * dt;
    if (GetAsyncKeyState(VK_PRIOR) & 0x8000) out->pitch_delta += 450.0f * dt; // PageUp = Look Up
    if (GetAsyncKeyState(VK_NEXT) & 0x8000)  out->pitch_delta -= 450.0f * dt; // PageDown = Look Down

    // Mouse look (non-inverted yaw + pitch)
    if (state->mouse_locked && GetForegroundWindow() == hwnd) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        POINT center = { (rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2 };
        ClientToScreen(hwnd, &center);

        POINT cur;
        if (GetCursorPos(&cur)) {
            int dx = cur.x - center.x;
            int dy = cur.y - center.y;
            if (dx != 0 || dy != 0) {
                out->turn_delta += (float)dx * PLAYER_MOUSE_SENS;
                out->pitch_delta -= (float)dy * PLAYER_PITCH_SENS;
                SetCursorPos(center.x, center.y);
            }
        }
    }
}

#endif // GAME_INPUT_H
