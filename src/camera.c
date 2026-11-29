/*
 * Orbit camera: WASD/arrows pan, Q/E rotate, wheel zoom,
 * right-drag pan, middle-drag rotate.
 */
#include <math.h>

#include "game.h"

void CameraInit(void) {
    CameraRig* r = &G.rig;
    r->target = (Vector3){26, 0, 31};
    r->yaw = r->targetYaw = 45;
    r->pitch = 52;
    r->dist = r->targetDist = 16;
    r->cam.up = (Vector3){0, 1, 0};
    r->cam.fovy = 40;
    r->cam.projection = CAMERA_PERSPECTIVE;
}

void CameraFocus(Vector3 p) {
    G.rig.target = p;
}

void CameraUpdate(float dt) {
    CameraRig* r = &G.rig;
    bool ui = UiWantsMouse();
    float pan = r->dist * 0.9f * dt;
    float yawR = r->yaw * DEG2RAD;
    Vector3 fwd = {-sinf(yawR), 0, -cosf(yawR)};
    Vector3 right = {cosf(yawR), 0, -sinf(yawR)};

    if (IsKeyDown(KEY_LEFT_SHIFT)) {
        pan *= 2.0f;
    }

    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) {
        r->target = Vector3Add(r->target, Vector3Scale(fwd, pan));
    }

    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) {
        r->target = Vector3Subtract(r->target, Vector3Scale(fwd, pan));
    }

    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) {
        r->target = Vector3Add(r->target, Vector3Scale(right, pan));
    }

    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) {
        r->target = Vector3Subtract(r->target, Vector3Scale(right, pan));
    }

    if (IsKeyPressed(KEY_Q)) {
        r->targetYaw -= 45;
    }

    if (IsKeyPressed(KEY_E)) {
        r->targetYaw += 45;
    }

    if (IsKeyDown(KEY_PAGE_UP)) {
        r->pitch = fminf(80, r->pitch + 40 * dt);
    }

    if (IsKeyDown(KEY_PAGE_DOWN)) {
        r->pitch = fmaxf(25, r->pitch - 40 * dt);
    }

    if (!ui) {
        float wheel = GetMouseWheelMove();

        if (wheel != 0) {
            r->targetDist = Clamp(r->targetDist * (1.0f - wheel * 0.12f), 4, 60);
        }
    }

    if (IsKeyDown(KEY_EQUAL) || IsKeyDown(KEY_KP_ADD)) {
        r->targetDist = Clamp(r->targetDist * (1 - dt * 1.5f), 4, 60);
    }

    if (IsKeyDown(KEY_MINUS) || IsKeyDown(KEY_KP_SUBTRACT)) {
        r->targetDist = Clamp(r->targetDist * (1 + dt * 1.5f), 4, 60);
    }

    Vector2 md = GetMouseDelta();

    if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) && !ui) {
        r->targetYaw -= md.x * 0.3f;
        r->pitch = Clamp(r->pitch + md.y * 0.2f, 25, 80);
    }

    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && !ui && G.ui.tool == TOOL_SELECT) {
        float k = r->dist * 0.0022f;
        r->target = Vector3Add(r->target, Vector3Scale(right, -md.x * k));
        r->target = Vector3Add(r->target, Vector3Scale(fwd, md.y * k));
    }

    r->target.x = Clamp(r->target.x, -4, MAP_W + 4);
    r->target.z = Clamp(r->target.z, -4, MAP_H + 4);
    r->yaw = Lerp(r->yaw, r->targetYaw, Clamp01(dt * 8));
    r->dist = Lerp(r->dist, r->targetDist, Clamp01(dt * 8));

    float p = r->pitch * DEG2RAD, y = r->yaw * DEG2RAD;
    Vector3 off = {sinf(y) * cosf(p) * r->dist, sinf(p) * r->dist, cosf(y) * cosf(p) * r->dist};
    r->cam.target = r->target;
    r->cam.position = Vector3Add(r->target, off);
}
