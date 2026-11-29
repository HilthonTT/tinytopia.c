/*
 * Particle effects: floating coins/hearts/stars (3D models from the
 * platformer kit), smoke, sparks, snow, and floating text.
 */
#include <math.h>
#include <string.h>

#include "game.h"
#include "rlgl.h"

static int s_coin = -1, s_heart = -1, s_star = -1;

void FxSpawn(FxType t, Vector3 pos, Vector3 vel, float life, float size, Color c) {
    for (int i = 0; i < MAX_FX; i++) {
        Fx* f = &G.fx[i];

        if (f->alive) {
            continue;
        }

        memset(f, 0, sizeof(*f));
        f->alive = true;
        f->type = t;
        f->pos = pos;
        f->vel = vel;
        f->life = f->maxLife = life;
        f->size = size;
        f->color = c;
        return;
    }
}

void FxText(Vector3 pos, const char* text, Color c) {
    for (int i = 0; i < MAX_FX; i++) {
        Fx* f = &G.fx[i];

        if (f->alive) {
            continue;
        }

        memset(f, 0, sizeof(*f));
        f->alive = true;
        f->type = FX_TEXT;
        f->pos = pos;
        f->vel = (Vector3){0, 0.5f, 0};
        f->life = f->maxLife = 1.6f;
        f->color = c;
        strncpy(f->text, text, sizeof(f->text) - 1);
        return;
    }
}

void FxUpdate(float dt) {
    if (s_coin < 0) {
        s_coin = ModelFind("platformer/coin-gold");
        s_heart = ModelFind("platformer/heart");
        s_star = ModelFind("platformer/star");
    }

    for (int i = 0; i < MAX_FX; i++) {
        Fx* f = &G.fx[i];

        if (!f->alive) {
            continue;
        }

        f->life -= dt;

        if (f->life <= 0) {
            f->alive = false;
            continue;
        }

        f->pos = Vector3Add(f->pos, Vector3Scale(f->vel, dt));

        switch (f->type) {
            case FX_SMOKE:
                f->size += dt * 0.15f;
                f->vel.x += sinf(G.time + i) * dt * 0.1f;
                break;
            case FX_SPARK:
                f->vel.y -= dt * 2.0f;
                break;
            case FX_STAR:
                f->vel.y -= dt * 1.5f;
                break;
            case FX_SNOW:
                f->pos.x += sinf(G.time * 1.3f + i) * dt * 0.2f;

                if (f->pos.y < 0) {
                    f->alive = false;
                }
                break;
            case FX_DUST:
                f->size += dt * 0.3f;
                break;
            default:
                break;
        }
    }
    /* ambient snow in winter around the camera */
    if (G.season == SEASON_WINTER) {
        /* ~60 flakes per second regardless of frame rate */
        static float acc;
        acc += dt * 60;
        int n = (int)acc;
        acc -= n;

        for (int k = 0; k < n; k++) {
            Vector3 p = {G.rig.target.x + RandRange(-14, 14), RandRange(5, 9),
                         G.rig.target.z + RandRange(-14, 14)};
            FxSpawn(FX_SNOW, p, (Vector3){0, -RandRange(0.6f, 1.1f), 0}, 10,
                    RandRange(0.02f, 0.04f), WHITE);
        }
    }
}

void FxDraw(void) {
    for (int i = 0; i < MAX_FX; i++) {
        Fx* f = &G.fx[i];

        if (!f->alive) {
            continue;
        }

        float spin = (f->maxLife - f->life) * 360.0f;

        switch (f->type) {
            case FX_COIN:
                DrawModelLit(s_coin, f->pos, spin, f->size * 2.0f, WHITE);
                break;
            case FX_HEART:
                DrawModelLit(s_heart, f->pos, spin * 0.5f, f->size * 1.6f, WHITE);
                break;
            case FX_STAR:
                DrawModelLit(s_star, f->pos, spin, f->size * 1.5f, WHITE);
                break;
            default:
                break;
        }
    }
    /* flush first: depth-mask state is not part of the rlgl batch */
    rlDrawRenderBatchActive();
    rlDisableDepthMask();

    for (int i = 0; i < MAX_FX; i++) {
        Fx* f = &G.fx[i];

        if (!f->alive) {
            continue;
        }

        float a = f->maxLife > 0 ? Clamp01(f->life / f->maxLife * 2.0f) : 0.0f;

        switch (f->type) {
            case FX_SMOKE:
                DrawSphereEx(f->pos, f->size, 5, 6, Fade(f->color, a * 0.55f));
                break;
            case FX_DUST:
                DrawSphereEx(f->pos, f->size, 4, 5, Fade(f->color, a * 0.4f));
                break;
            case FX_SPARK:
                DrawCube(f->pos, f->size, f->size, f->size, Fade(f->color, a));
                break;
            case FX_SNOW:
                DrawCube(f->pos, f->size, f->size, f->size, Fade(WHITE, 0.9f));
                break;
            default:
                break;
        }
    }

    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

void FxDraw2D(void) {
    Font font = UiFont();

    for (int i = 0; i < MAX_FX; i++) {
        Fx* f = &G.fx[i];

        if (!f->alive || f->type != FX_TEXT) {
            continue;
        }

        Vector2 s = GetWorldToScreen(f->pos, G.rig.cam);
        float a = f->maxLife > 0 ? Clamp01(f->life / f->maxLife * 2.0f) : 0.0f;
        Vector2 sz = MeasureTextEx(font, f->text, 20, 1);
        DrawTextEx(font, f->text, (Vector2){s.x - sz.x / 2 + 2, s.y + 2}, 20, 1,
                   Fade(BLACK, a * 0.6f));
        DrawTextEx(font, f->text, (Vector2){s.x - sz.x / 2, s.y}, 20, 1, Fade(f->color, a));
    }
}
