/*
 * World interaction: selecting, placing buildings, drawing roads/paths,
 * bulldozing and terraforming.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "rlgl.h"

#define ROAD_COST    25
#define PATH_COST    10
#define TERRAIN_COST 15

static bool s_manualRot;
static int s_lastPaintX = -1, s_lastPaintZ = -1;
static char s_reason[96];
static int s_previewVariant;

static void Anchor(int def, int x, int z, int rot, int* ox, int* oz) {
    int w, h;
    FootprintSize(def, rot, &w, &h);
    *ox = x - (w - 1) / 2;
    *oz = z - (h - 1) / 2;
}

/* rotate so the front faces a road if possible */
static int AutoRot(int def, int x, int z, int fallback) {
    static const int dx[4] = {0, 1, 0, -1}, dz[4] = {1, 0, -1, 0}; /* front dir per rot */
    for (int k = 0; k < 4; k++) {
        int rot = (fallback + k) % 4;
        int ox, oz, w, h;
        Anchor(def, x, z, rot, &ox, &oz);
        FootprintSize(def, rot, &w, &h);
        int len = (rot & 1) ? h : w;

        for (int i = 0; i < len; i++) {
            int tx, tz;

            if (dx[rot] == 0) {
                tx = ox + i;
                tz = dz[rot] > 0 ? oz + h : oz - 1;
            } else {
                tz = oz + i;
                tx = dx[rot] > 0 ? ox + w : ox - 1;
            }

            if (IsWalkable(tx, tz)) {
                return rot;
            }
        }
    }

    return fallback;
}

/* L-shaped line from drag start to the current tile */
static int LineTiles(int x0, int z0, int x1, int z1, int* out) {
    int n = 0;
    int sx = x1 > x0 ? 1 : -1, sz = z1 > z0 ? 1 : -1;
    bool xFirst = abs(x1 - x0) >= abs(z1 - z0);

    if (xFirst) {
        for (int x = x0; x != x1 + sx; x += sx) {
            out[n++] = x + z0 * MAP_W;
        }

        for (int z = z0 + sz; z != z1 + sz; z += sz) {
            if (z != z0) {
                out[n++] = x1 + z * MAP_W;
            }
        }
    } else {
        for (int z = z0; z != z1 + sz; z += sz) {
            out[n++] = x0 + z * MAP_W;
        }

        for (int x = x0 + sx; x != x1 + sx; x += sx) {
            if (x != x0) {
                out[n++] = x + z1 * MAP_W;
            }
        }
    }

    return n;
}

static bool WayOk(int x, int z) {
    Tile* t = TileAt(x, z);
    return t && t->building < 0 && t->terrain != TERRAIN_WATER;
}

static void SelectAtMouse(void) {
    Ray r = MouseRay();
    int best = -1;
    float bestD = 1e9f;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive || c->state == CS_HOME || c->state == CS_INSIDE) {
            continue;
        }

        RayCollision rc =
            GetRayCollisionSphere(r, Vector3Add(c->pos, (Vector3){0, 0.18f, 0}), 0.2f);
        if (rc.hit && rc.distance < bestD) {
            bestD = rc.distance;
            best = i;
        }
    }

    if (best >= 0) {
        G.ui.selectedCitizen = best;
        G.ui.selectedBuilding = -1;
        PlaySfx(SFX_POP);
        return;
    }

    int x, z;

    if (PickTile(&x, &z)) {
        int b = BuildingAt(x, z);
        G.ui.selectedBuilding = b;
        G.ui.selectedCitizen = -1;

        if (b >= 0) {
            PlaySfx(SFX_POP);
        }
    }
}

void BuildUpdate(void) {
    UiState* u = &G.ui;
    int x = -1, z = -1;
    bool hit = !u->mouseOverUI && PickTile(&x, &z);
    u->hoverX = hit ? x : -1;
    u->hoverZ = hit ? z : -1;

    if (IsKeyPressed(KEY_R) && u->tool == TOOL_BUILD) {
        u->rot = (u->rot + 1) % 4;
        s_manualRot = true;
        PlaySfx(SFX_TICK);
    }

    if ((IsKeyPressed(KEY_ESCAPE) ||
         (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !u->mouseOverUI)) &&
        u->tool != TOOL_SELECT) {
        u->tool = TOOL_SELECT;
        u->dragging = false;
        PlaySfx(SFX_CLOSE);
        return;
    }

    if (!hit) {
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            u->dragging = false;
        }

        return;
    }

    switch (u->tool) {
        case TOOL_SELECT:
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                SelectAtMouse();
            }
            break;

        case TOOL_BUILD: {
            int def = u->buildDef;

            if (def < 0) {
                break;
            }

            const BuildingDef* d = &DEFS[def];
            int rot = s_manualRot ? u->rot : AutoRot(def, x, z, u->rot);

            if (!s_manualRot) {
                u->rot = rot;
            }

            int ox, oz;
            Anchor(def, x, z, rot, &ox, &oz);
            u->hoverValid = CanPlace(def, ox, oz, rot, s_reason, sizeof s_reason);
            bool paint = d->w == 1 && d->h == 1 && d->kind == KIND_DECOR;
            bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) ||
                         (paint && IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
                          (x != s_lastPaintX || z != s_lastPaintZ));
            if (click) {
                s_lastPaintX = x;
                s_lastPaintZ = z;

                if (u->hoverValid) {
                    int b = PlaceBuilding(def, ox, oz, rot, false);

                    if (b >= 0) {
                        if (d->variantCount > 0) {
                            G.buildings[b].variant = s_previewVariant % d->variantCount;
                        }

                        s_previewVariant = RandInt(0, 99);
                        PlaySfx(SFX_BUILD);

                        for (int k = 0; k < 8; k++) {
                            FxSpawn(FX_DUST,
                                    Vector3Add(BuildingCenter(&G.buildings[b]),
                                               (Vector3){RandRange(-0.5f, 0.5f), 0.1f,
                                                         RandRange(-0.5f, 0.5f)}),
                                    (Vector3){RandRange(-0.3f, 0.3f), 0.4f, RandRange(-0.3f, 0.3f)},
                                    0.8f, 0.1f, (Color){220, 210, 190, 255});
                        }

                        if (d->kind != KIND_DECOR && G.buildings[b].entX < 0) {
                            Notify(TextFormat("%s needs a road or path at its entrance!", d->name),
                                   EMO_ALERT, ORANGE, b, -1);
                        }

                        if (d->unique) {
                            u->tool = TOOL_SELECT;
                        }
                    }
                } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    Notify(s_reason, EMO_ANGER, RED, -1, -1);
                    PlaySfx(SFX_ERROR);
                }
            }

            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                s_lastPaintX = -1;
            }
            break;
        }

        case TOOL_ROAD:
        case TOOL_PATH:
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                u->dragging = true;
                u->dragX = x;
                u->dragZ = z;
            }

            if (u->dragging && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                static int tiles[MAP_W * 4];
                int n = LineTiles(u->dragX, u->dragZ, x, z, tiles);
                int built = 0;
                int cost = u->tool == TOOL_ROAD ? ROAD_COST : PATH_COST;
                WayType w = u->tool == TOOL_ROAD ? WAY_ROAD : WAY_PATH;

                for (int i = 0; i < n; i++) {
                    int tx = tiles[i] % MAP_W, tz = tiles[i] / MAP_W;

                    if (!WayOk(tx, tz) || G.tiles[tx][tz].way == w) {
                        continue;
                    }

                    if (!Spend((float)cost)) {
                        Notify("Out of money!", EMO_SAD, RED, -1, -1);
                        break;
                    }

                    WorldSetWay(tx, tz, w);
                    built++;
                }

                if (built > 0) {
                    WorldUpdateWayMasks();
                    RecomputeEntrances();
                    PlaySfx(SFX_ROAD);
                }

                u->dragging = false;
            }
            break;

        case TOOL_BULLDOZE:
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                u->dragging = true;
                u->dragX = x;
                u->dragZ = z;
            }

            if (u->dragging && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                int x0 = u->dragX < x ? u->dragX : x, x1 = u->dragX < x ? x : u->dragX;
                int z0 = u->dragZ < z ? u->dragZ : z, z1 = u->dragZ < z ? z : u->dragZ;
                int removed = 0;

                for (int i = x0; i <= x1; i++) {
                    for (int k = z0; k <= z1; k++) {
                        Tile* t = TileAt(i, k);

                        if (t && t->building >= 0) {
                            Building* b = &G.buildings[t->building];

                            if (strcmp(DEFS[b->def].id, "townhall") == 0 &&
                                (x0 != x1 || z0 != z1)) {
                                continue;
                            }
                        }

                        if (Bulldoze(i, k)) {
                            removed++;
                            FxSpawn(FX_DUST, (Vector3){i + 0.5f, 0.2f, k + 0.5f},
                                    (Vector3){0, 0.5f, 0}, 0.9f, 0.15f,
                                    (Color){200, 190, 170, 255});
                        }
                    }
                }

                if (removed) {
                    PlaySfx(SFX_DEMOLISH);
                }

                u->dragging = false;
            }
            break;

        case TOOL_TERRAIN:
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && (x != s_lastPaintX || z != s_lastPaintZ)) {
                s_lastPaintX = x;
                s_lastPaintZ = z;
                Tile* t = TileAt(x, z);

                if (t && t->building < 0 && !t->way && t->terrain != u->terrainBrush) {
                    if (Spend(TERRAIN_COST)) {
                        t->terrain = (uint8_t)u->terrainBrush;
                        PlaySfx(SFX_TICK);
                        WorldUpdateFields();
                    }
                }
            }

            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                s_lastPaintX = -1;
            }
            break;
    }
}

void BuildResetRotation(void) {
    s_manualRot = false;
    s_previewVariant = RandInt(0, 99);
}

const char* BuildReason(void) {
    return s_reason;
}

static void TileQuad(int x, int z, float y, Color c) {
    DrawCube((Vector3){x + 0.5f, y, z + 0.5f}, 0.96f, 0.02f, 0.96f, c);
}

void BuildDrawPreview(void) {
    UiState* u = &G.ui;

    if (u->hoverX < 0) {
        return;
    }

    int x = u->hoverX, z = u->hoverZ;
    rlDisableDepthMask();

    switch (u->tool) {
        case TOOL_SELECT:
            DrawCubeWires((Vector3){x + 0.5f, 0.02f, z + 0.5f}, 1, 0.02f, 1, Fade(WHITE, 0.6f));
            break;
        case TOOL_BUILD: {
            if (u->buildDef < 0) {
                break;
            }

            int ox, oz, w, h;
            Anchor(u->buildDef, x, z, u->rot, &ox, &oz);
            FootprintSize(u->buildDef, u->rot, &w, &h);
            Color c = u->hoverValid ? (Color){80, 255, 120, 90} : (Color){255, 70, 60, 90};

            for (int i = 0; i < w; i++) {
                for (int k = 0; k < h; k++) {
                    TileQuad(ox + i, oz + k, 0.02f, c);
                }
            }
            /* entrance marker */
            static const int fx[4] = {0, 1, 0, -1}, fz[4] = {1, 0, -1, 0};
            Vector3 cen = {ox + w * 0.5f, 0.05f, oz + h * 0.5f};
            Vector3 front = {cen.x + fx[u->rot] * (w * 0.5f + 0.3f), 0.05f,
                             cen.z + fz[u->rot] * (h * 0.5f + 0.3f)};
            if (DEFS[u->buildDef].kind != KIND_DECOR) {
                DrawCylinderEx(cen, front, 0.04f, 0.04f, 4, Fade(YELLOW, 0.8f));
            }

            rlEnableDepthMask();
            RenderBuildingGhost(u->buildDef, ox, oz, u->rot, s_previewVariant, u->hoverValid);
            rlDisableDepthMask();
            break;
        }
        case TOOL_ROAD:
        case TOOL_PATH: {
            if (!u->dragging) {
                TileQuad(x, z, 0.03f, Fade(u->tool == TOOL_ROAD ? SKYBLUE : BEIGE, 0.6f));
                break;
            }

            static int tiles[MAP_W * 4];
            int n = LineTiles(u->dragX, u->dragZ, x, z, tiles);
            int cost = 0;

            for (int i = 0; i < n; i++) {
                int tx = tiles[i] % MAP_W, tz = tiles[i] / MAP_W;
                bool ok = WayOk(tx, tz);

                if (ok) {
                    cost += u->tool == TOOL_ROAD ? ROAD_COST : PATH_COST;
                }

                TileQuad(tx, tz, 0.03f,
                         ok ? Fade(u->tool == TOOL_ROAD ? SKYBLUE : BEIGE, 0.6f) : Fade(RED, 0.5f));
            }

            snprintf(u->tooltip, sizeof(u->tooltip), "%d tiles - %s", n, FmtMoney((float)cost));
            u->tooltipTimer = 0.1f;
            break;
        }
        case TOOL_BULLDOZE: {
            int x0 = u->dragging ? (u->dragX < x ? u->dragX : x) : x,
                x1 = u->dragging ? (u->dragX < x ? x : u->dragX) : x;
            int z0 = u->dragging ? (u->dragZ < z ? u->dragZ : z) : z,
                z1 = u->dragging ? (u->dragZ < z ? z : u->dragZ) : z;
            for (int i = x0; i <= x1; i++) {
                for (int k = z0; k <= z1; k++) {
                    TileQuad(i, k, 0.04f, Fade(RED, 0.45f));
                }
            }
            break;
        }
        case TOOL_TERRAIN: {
            Color c = u->terrainBrush == TERRAIN_WATER
                          ? SKYBLUE
                          : (u->terrainBrush == TERRAIN_SAND ? GOLD : LIME);
            TileQuad(x, z, 0.03f, Fade(c, 0.6f));
            break;
        }
    }

    rlEnableDepthMask();
}
