#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

bool InBounds(int x, int z) {
    return x >= 0 && z >= 0 && x < MAP_W && z < MAP_H;
}

Tile* TileAt(int x, int z) {
    return InBounds(x, z) ? &G.tiles[x][z] : NULL;
}

bool IsWalkable(int x, int z) {
    return InBounds(x, z) && G.tiles[x][z].way != WAY_NONE;
}

bool IsDrivable(int x, int z) {
    return InBounds(x, z) && G.tiles[x][z].way == WAY_ROAD;
}

float TileHeight(int x, int z) {
    (void)x;
    (void)z;
    return 0.0f;
}

Vector3 TileCenter(int x, int z) {
    return (Vector3){x + 0.5f, 0, z + 0.5f};
}

static const int DX[4] = {0, 1, 0, -1};
static const int DZ[4] = {-1, 0, 1, 0};

/* ------------------------------------------------------------------ */
/* Terrain generation                                                   */
/* ------------------------------------------------------------------ */
static float Hash2(int x, int z, unsigned seed) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)z * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)(h & 0xFFFF) / 65535.0f;
}

static float ValueNoise(float x, float z, unsigned seed) {
    int ix = (int)floorf(x), iz = (int)floorf(z);
    float fx = x - ix, fz = z - iz;
    fx = fx * fx * (3 - 2 * fx);
    fz = fz * fz * (3 - 2 * fz);
    float a = Hash2(ix, iz, seed), b = Hash2(ix + 1, iz, seed);
    float c = Hash2(ix, iz + 1, seed), d = Hash2(ix + 1, iz + 1, seed);
    return Lerp(Lerp(a, b, fx), Lerp(c, d, fx), fz);
}

static float Fbm(float x, float z, unsigned seed) {
    float v = 0, amp = 0.5f, f = 1;

    for (int o = 0; o < 4; o++) {
        v += ValueNoise(x * f, z * f, seed + o * 17) * amp;
        f *= 2;
        amp *= 0.5f;
    }

    return v;
}

void WorldGenerate(unsigned seed) {
    SeedRand(seed);

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            Tile* t = &G.tiles[x][z];
            memset(t, 0, sizeof(*t));
            t->building = -1;
            t->variant = (uint8_t)RandInt(0, 255);

            /* coast along the east side, a lake and a winding river */
            float n = Fbm(x * 0.08f, z * 0.08f, seed);
            float coast = (float)(x - (MAP_W - 12)) / 8.0f + (n - 0.5f) * 1.2f;
            float lakeD = Vector2Distance((Vector2){(float)x, (float)z}, (Vector2){14, 46}) / 7.0f +
                          (n - 0.5f) * 0.8f;
            float river = fabsf(z - (20 + sinf(x * 0.18f) * 4 + (n - 0.5f) * 3)) - 1.2f;
            bool water = coast > 0.5f || lakeD < 1.0f || (river < 0 && x > 36);
            bool sand = !water && (coast > 0.1f || lakeD < 1.35f || (river < 1.0f && x > 36));
            t->terrain = water ? TERRAIN_WATER : (sand ? TERRAIN_SAND : TERRAIN_GRASS);
        }
    }

    /* starter road: from the west edge to the middle with a cross street */
    for (int x = 0; x <= 34; x++) {
        WorldSetWay(x, 30, WAY_ROAD);
    }

    for (int z = 22; z <= 40; z++) {
        WorldSetWay(26, z, WAY_ROAD);
    }

    for (int x = 18; x <= 26; x++) {
        WorldSetWay(x, 36, WAY_ROAD);
    }

    WorldUpdateWayMasks();

    /* forests: scattered tree clusters */
    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            Tile* t = &G.tiles[x][z];

            if (t->terrain != TERRAIN_GRASS || t->way) {
                continue;
            }

            float f = Fbm(x * 0.13f + 50, z * 0.13f + 50, seed + 99);

            if (abs(x - 26) < 6 && abs(z - 31) < 7) {
                continue; /* keep town centre clear */
            }

            if (f > 0.62f && RandF() < 0.55f) {
                PlaceBuilding(DefFind(RandF() < 0.7f ? "tree" : "pine"), x, z, RandInt(0, 3), true);
            } else if (f > 0.55f && RandF() < 0.08f) {
                PlaceBuilding(DefFind(RandF() < 0.5f ? "rocks" : "flowers"), x, z, RandInt(0, 3),
                              true);
            }
        }
    }

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            if (G.tiles[x][z].terrain == TERRAIN_SAND && G.tiles[x][z].building < 0 &&
                !G.tiles[x][z].way && RandF() < 0.05f) {
                PlaceBuilding(DefFind("palm"), x, z, RandInt(0, 3), true);
            }
        }
    }

    RecomputeEntrances();
    WorldUpdateFields();
}

/* ------------------------------------------------------------------ */
/* Roads & paths                                                        */
/* ------------------------------------------------------------------ */
void WorldSetWay(int x, int z, WayType w) {
    if (!InBounds(x, z)) {
        return;
    }

    G.tiles[x][z].way = (uint8_t)w;
    G.roadsDirty = true;
}

void WorldUpdateWayMasks(void) {
    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            Tile* t = &G.tiles[x][z];
            t->wayMask = 0;

            if (!t->way) {
                continue;
            }

            for (int d = 0; d < 4; d++) {
                Tile* n = TileAt(x + DX[d], z + DZ[d]);

                if (!n || !n->way) {
                    continue;
                }

                if (t->way == WAY_ROAD && n->way != WAY_ROAD) {
                    continue;
                }

                t->wayMask |= (uint8_t)(1 << d);
            }
            /* street lamps on some straight road tiles */
            t->decoLamp = (t->way == WAY_ROAD && (t->wayMask == 0x5 || t->wayMask == 0xA) &&
                           ((x * 7 + z * 13) % 5 == 0))
                              ? 1
                              : 0;
        }
    }

    G.roadsDirty = false;
}

/* ------------------------------------------------------------------ */
/* Buildings                                                            */
/* ------------------------------------------------------------------ */
void FootprintSize(int def, int rot, int* w, int* h) {
    const BuildingDef* d = &DEFS[def];

    if (rot & 1) {
        *w = d->h;
        *h = d->w;
    } else {
        *w = d->w;
        *h = d->h;
    }
}

int BuildingAt(int x, int z) {
    if (!InBounds(x, z)) {
        return -1;
    }

    return G.tiles[x][z].building;
}

bool CanPlace(int def, int x, int z, int rot, char* reason, int reasonLen) {
    const BuildingDef* d = &DEFS[def];
    int w, h;
    FootprintSize(def, rot, &w, &h);

    if (d->unlockPop > G.eco.population) {
        snprintf(reason, reasonLen, "Unlocks at %d citizens", d->unlockPop);
        return false;
    }

    if (d->unique && CountBuildings(def) > 0) {
        snprintf(reason, reasonLen, "You can only have one");
        return false;
    }

    for (int i = 0; i < w; i++) {
        for (int k = 0; k < h; k++) {
            Tile* t = TileAt(x + i, z + k);

            if (!t) {
                snprintf(reason, reasonLen, "Out of bounds");
                return false;
            }

            if (t->building >= 0) {
                snprintf(reason, reasonLen, "Something is in the way");
                return false;
            }

            if (t->way) {
                snprintf(reason, reasonLen, "Can't build on roads");
                return false;
            }

            if (t->terrain == TERRAIN_WATER && !d->waterOk) {
                snprintf(reason, reasonLen, "Can't build on water");
                return false;
            }
        }
    }

    if (G.eco.money < d->cost) {
        snprintf(reason, reasonLen, "Not enough money (%s)", FmtMoney((float)d->cost));
        return false;
    }

    reason[0] = 0;
    return true;
}

static void ComputeEntrance(Building* b) {
    const BuildingDef* d = &DEFS[b->def];
    b->entX = b->entZ = -1;

    if (d->kind == KIND_DECOR || d->kind == KIND_ENERGY) {
        return;
    }

    int front = (2 + b->rot * 1) % 4; /* rot0 front = S(+Z)=2, rot1 = E? computed below */
    /* front direction per rotation: rot0 +Z (S), rot1 +X (E), rot2 -Z (N), rot3
   * -X (W) */
    static const int frontDir[4] = {DIR_S, DIR_E, DIR_N, DIR_W};
    front = frontDir[b->rot & 3];

    for (int pass = 0; pass < 2; pass++) {
        float best = 1e9f;

        for (int d4 = 0; d4 < 4; d4++) {
            if (pass == 0 && d4 != front) {
                continue;
            }
            /* tiles along the side d4 */
            int len = (d4 == DIR_N || d4 == DIR_S) ? b->w : b->h;

            for (int i = 0; i < len; i++) {
                int tx, tz;

                switch (d4) {
                    case DIR_N:
                        tx = b->x + i;
                        tz = b->z - 1;
                        break;
                    case DIR_S:
                        tx = b->x + i;
                        tz = b->z + b->h;
                        break;
                    case DIR_E:
                        tx = b->x + b->w;
                        tz = b->z + i;
                        break;
                    default:
                        tx = b->x - 1;
                        tz = b->z + i;
                        break;
                }

                if (!IsWalkable(tx, tz)) {
                    continue;
                }

                float c = fabsf(i - (len - 1) * 0.5f);

                if (c < best) {
                    best = c;
                    b->entX = tx;
                    b->entZ = tz;
                }
            }
        }

        if (b->entX >= 0) {
            return;
        }
    }
}

void RecomputeEntrances(void) {
    for (int i = 0; i < G.buildingCount; i++) {
        if (G.buildings[i].alive) {
            ComputeEntrance(&G.buildings[i]);
        }
    }
}

static const char* s_streetNames[] = {"Maple",  "Oak",    "Willow", "Cedar",   "Birch",
                                      "Elm",    "Pine",   "Aspen",  "Juniper", "Hazel",
                                      "Sunny",  "Rosy",   "Clover", "Pebble",  "Bramble",
                                      "Cherry", "Meadow", "Brook",  "Harbor",  "Lantern"};

int PlaceBuilding(int def, int x, int z, int rot, bool free) {
    if (def < 0 || def >= DEF_COUNT) {
        return -1;
    }

    {
        /* never place outside the map or on top of another building: the
         * tile -> building index would be overwritten and the old building's
         * tiles would point at the wrong owner */
        int fw, fh;
        FootprintSize(def, rot, &fw, &fh);

        for (int i = 0; i < fw; i++) {
            for (int k = 0; k < fh; k++) {
                Tile* t = TileAt(x + i, z + k);

                if (!t || t->building >= 0) {
                    return -1;
                }
            }
        }
    }

    int idx = -1;

    for (int i = 0; i < G.buildingCount; i++) {
        if (!G.buildings[i].alive) {
            idx = i;
            break;
        }
    }

    if (idx < 0) {
        if (G.buildingCount >= MAX_BUILDINGS) {
            return -1;
        }

        idx = G.buildingCount++;
    }

    Building* b = &G.buildings[idx];
    memset(b, 0, sizeof(*b));
    const BuildingDef* d = &DEFS[def];
    b->alive = true;
    b->def = def;
    b->x = x;
    b->z = z;
    b->rot = rot & 3;
    FootprintSize(def, rot, &b->w, &b->h);
    b->variant = d->variantCount > 0 ? RandInt(0, d->variantCount - 1) : 0;
    b->built = free ? 1.0f : 0.0f;
    b->rating = 70;
    b->animT = RandF() * 10;

    if (d->kind != KIND_DECOR) {
        snprintf(b->name, sizeof(b->name), "%s %s", s_streetNames[RandInt(0, 19)], d->name);
    } else {
        snprintf(b->name, sizeof(b->name), "%s", d->name);
    }

    for (int i = 0; i < b->w; i++) {
        for (int k = 0; k < b->h; k++) {
            G.tiles[x + i][z + k].building = (int16_t)idx;
        }
    }

    if (!free) {
        G.eco.money -= d->cost;
        G.eco.expensesToday += d->cost;
    }

    ComputeEntrance(b);

    if (d->ride == RIDE_PETS) {
        for (int i = 0; i < 4; i++) {
            Vector3 c = BuildingCenter(b);
            PetSpawn(-1, idx,
                     (Vector3){c.x + RandRange(-0.8f, 0.8f), 0, c.z + RandRange(-0.8f, 0.8f)});
        }
    }

    WorldUpdateFields();
    return idx;
}

void RemoveBuilding(int idx, bool refund) {
    if (idx < 0 || idx >= G.buildingCount) {
        return;
    }

    Building* b = &G.buildings[idx];

    if (!b->alive) {
        return;
    }

    for (int i = 0; i < b->w; i++) {
        for (int k = 0; k < b->h; k++) {
            if (InBounds(b->x + i, b->z + k)) {
                G.tiles[b->x + i][b->z + k].building = -1;
            }
        }
    }

    if (refund) {
        G.eco.money += DEFS[b->def].cost * 0.4f;
    }

    b->alive = false;
    CitizensOnBuildingRemoved(idx);
    PetsOnBuildingRemoved(idx);

    if (G.ui.selectedBuilding == idx) {
        G.ui.selectedBuilding = -1;
    }

    for (int i = 0; i < MAX_NOTES; i++) {
        if (G.notes[i].focusBuilding == idx) {
            G.notes[i].focusBuilding = -1;
        }
    }

    WorldUpdateFields();
}

bool Bulldoze(int x, int z) {
    Tile* t = TileAt(x, z);

    if (!t) {
        return false;
    }

    if (t->building >= 0) {
        RemoveBuilding(t->building, true);
        return true;
    }

    if (t->way) {
        WorldSetWay(x, z, WAY_NONE);
        WorldUpdateWayMasks();
        RecomputeEntrances();
        return true;
    }

    return false;
}

Vector3 BuildingCenter(const Building* b) {
    return (Vector3){b->x + b->w * 0.5f, 0, b->z + b->h * 0.5f};
}

Vector3 BuildingDoor(const Building* b) {
    if (b->entX < 0) {
        return BuildingCenter(b);
    }

    Vector3 e = TileCenter(b->entX, b->entZ);
    Vector3 c = BuildingCenter(b);
    Vector3 dir = Vector3Subtract(c, e);

    if (fabsf(dir.x) > fabsf(dir.z)) {
        dir = (Vector3){dir.x > 0 ? 1.0f : -1.0f, 0, 0};
    } else {
        dir = (Vector3){0, 0, dir.z > 0 ? 1.0f : -1.0f};
    }

    return Vector3Add(e, Vector3Scale(dir, 0.55f));
}

int CountBuildings(int def) {
    int n = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        if (G.buildings[i].alive && G.buildings[i].def == def) {
            n++;
        }
    }

    return n;
}

int RoadEdgeTile(int* ox, int* oz) {
    for (int i = 0; i < MAP_W; i++) {
        if (IsDrivable(0, i)) {
            *ox = 0;
            *oz = i;
            return 1;
        }

        if (IsDrivable(i, 0)) {
            *ox = i;
            *oz = 0;
            return 1;
        }

        if (IsDrivable(MAP_W - 1, i)) {
            *ox = MAP_W - 1;
            *oz = i;
            return 1;
        }

        if (IsDrivable(i, MAP_H - 1)) {
            *ox = i;
            *oz = MAP_H - 1;
            return 1;
        }
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Environmental fields: beauty, pollution, service coverage            */
/* ------------------------------------------------------------------ */
void WorldUpdateFields(void) {
    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            Tile* t = &G.tiles[x][z];
            t->beauty = t->terrain == TERRAIN_SAND ? 0.5f : 0.0f;
            t->pollution = 0;

            for (int s = 0; s < 6; s++) {
                t->coverage[s] = 0;
            }

            if (t->terrain == TERRAIN_WATER) {
                t->beauty = 1.0f;
            }
        }
    }

    bool winter = G.season == SEASON_WINTER, autumn = G.season == SEASON_AUTUMN;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];
        Vector3 c = BuildingCenter(b);
        float beauty = d->beauty;

        if (d->tags & TAG_FESTIVE) {
            beauty *= winter ? 2.5f : 0.6f;
        }

        if (strcmp(d->id, "pumpkin") == 0 && autumn) {
            beauty *= 3.0f;
        }

        int r = (int)ceilf(fmaxf(d->radius, 2.0f));

        for (int x = (int)c.x - r - 1; x <= (int)c.x + r + 1; x++) {
            for (int z = (int)c.z - r - 1; z <= (int)c.z + r + 1; z++) {
                Tile* t = TileAt(x, z);

                if (!t) {
                    continue;
                }

                float dist = Vector2Distance((Vector2){x + 0.5f, z + 0.5f}, (Vector2){c.x, c.z});
                float f = Clamp01(1.0f - dist / (d->radius + 0.5f));

                if (f <= 0) {
                    continue;
                }

                t->beauty += beauty * f;
                t->pollution += d->pollution * f *
                                (d->kind == KIND_WORK && PolicyOn(POLICY_CLEAN_AIR) ? 0.5f : 1.0f);

                if (d->service != SERVICE_NONE) {
                    t->coverage[d->service] = fmaxf(t->coverage[d->service], f);
                }

                if (strcmp(d->id, "townhall") == 0) {
                    t->beauty += 0.5f * f;
                }
            }
        }
    }

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            Tile* t = &G.tiles[x][z];

            if (t->pollution < 0) {
                t->pollution = 0;
            }

            t->beauty -= t->litter * 0.5f + t->pollution * 0.4f;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Pathfinding: BFS over walkable / drivable tiles                      */
/* ------------------------------------------------------------------ */
static short s_prev[MAP_W * MAP_H];
static short s_queue[MAP_W * MAP_H];
static unsigned s_visit[MAP_W * MAP_H];
static unsigned s_stamp = 1;

int FindPath(int sx, int sz, int tx, int tz, short* out, int maxLen, bool drive) {
    if (!InBounds(sx, sz) || !InBounds(tx, tz)) {
        return 0;
    }

    bool (*ok)(int, int) = drive ? IsDrivable : IsWalkable;

    if (!ok(sx, sz) || !ok(tx, tz)) {
        return 0;
    }

    s_stamp++;

    if (s_stamp == 0) {
        memset(s_visit, 0, sizeof(s_visit));
        s_stamp = 1;
    }

    int head = 0, tail = 0;
    int start = sx + sz * MAP_W, goal = tx + tz * MAP_W;
    s_queue[tail++] = (short)start;
    s_visit[start] = s_stamp;
    s_prev[start] = -1;
    bool found = start == goal;

    while (head < tail && !found) {
        int cur = s_queue[head++];
        int cx = cur % MAP_W, cz = cur / MAP_W;

        /* randomise neighbour order slightly so crowds spread out */
        int off = (cur * 7) & 3;

        for (int k = 0; k < 4; k++) {
            int d = (k + off) & 3;
            int nx = cx + DX[d], nz = cz + DZ[d];

            if (!InBounds(nx, nz)) {
                continue;
            }

            int ni = nx + nz * MAP_W;

            if (s_visit[ni] == s_stamp || !ok(nx, nz)) {
                continue;
            }

            s_visit[ni] = s_stamp;
            s_prev[ni] = (short)cur;

            if (ni == goal) {
                found = true;
                break;
            }

            s_queue[tail++] = (short)ni;
        }
    }

    if (!found) {
        return 0;
    }

    int len = 0;

    for (int c = goal; c != -1; c = s_prev[c]) {
        len++;
    }

    if (len > maxLen) {
        return 0;
    }

    int i = len - 1;

    for (int c = goal; c != -1; c = s_prev[c]) {
        out[i--] = (short)c;
    }

    return len;
}
