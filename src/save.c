/*
 * Binary save files. Buildings are stored with their definition id so the
 * catalog can change between versions.
 */
#include <stdio.h>
#include <string.h>

#include "game.h"

#define SAVE_MAGIC   0x504F5454u /* "TTOP" */
#define SAVE_VERSION 1

static void WStr(FILE* f, const char* s) {
    int n = (int)strlen(s);
    fwrite(&n, 4, 1, f);
    fwrite(s, 1, n, f);
}

static bool RStr(FILE* f, char* out, int max) {
    int n = 0;

    if (fread(&n, 4, 1, f) != 1 || n < 0 || n >= max) {
        return false;
    }

    if (fread(out, 1, n, f) != (size_t)n) {
        return false;
    }

    out[n] = 0;
    return true;
}

bool SaveGame(const char* path) {
    FILE* f = fopen(path, "wb");

    if (!f) {
        return false;
    }

    unsigned magic = SAVE_MAGIC, ver = SAVE_VERSION;
    fwrite(&magic, 4, 1, f);
    fwrite(&ver, 4, 1, f);
    fwrite(&G.eco, sizeof(G.eco), 1, f);
    int season = G.season;
    fwrite(&season, 4, 1, f);
    fwrite(&G.rig.target, sizeof(Vector3), 1, f);
    fwrite(&G.rig.targetYaw, 4, 1, f);
    fwrite(&G.rig.targetDist, 4, 1, f);

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            Tile* t = &G.tiles[x][z];
            fwrite(&t->terrain, 1, 1, f);
            fwrite(&t->way, 1, 1, f);
            fwrite(&t->variant, 1, 1, f);
            fwrite(&t->litter, 4, 1, f);
        }
    }

    fwrite(&G.buildingCount, 4, 1, f);

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];
        unsigned char alive = b->alive;
        fwrite(&alive, 1, 1, f);

        if (!alive) {
            continue;
        }

        WStr(f, DEFS[b->def].id);
        fwrite(b, sizeof(*b), 1, f);
    }

    fwrite(G.citizens, sizeof(G.citizens), 1, f);
    fwrite(G.pets, sizeof(G.pets), 1, f);
    fwrite(&G.logCount, 4, 1, f);
    fwrite(G.log, sizeof(G.log), 1, f);
    fclose(f);
    return true;
}

bool LoadGame(const char* path) {
    FILE* f = fopen(path, "rb");

    if (!f) {
        return false;
    }

    unsigned magic = 0, ver = 0;

    if (fread(&magic, 4, 1, f) != 1 || fread(&ver, 4, 1, f) != 1 || magic != SAVE_MAGIC ||
        ver != SAVE_VERSION) {
        fclose(f);
        return false;
    }

    GameNew("", "BE", 1); /* reset everything */
    for (int i = 0; i < G.buildingCount; i++) {
        G.buildings[i].alive = false;
    }

    G.buildingCount = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        G.citizens[i].alive = false;
    }

    for (int i = 0; i < MAX_PETS; i++) {
        G.pets[i].alive = false;
    }

    bool ok = fread(&G.eco, sizeof(G.eco), 1, f) == 1;
    int season = 0;
    ok = ok && fread(&season, 4, 1, f) == 1;
    G.season = (Season)season;
    ok = ok && fread(&G.rig.target, sizeof(Vector3), 1, f) == 1;
    ok = ok && fread(&G.rig.targetYaw, 4, 1, f) == 1 && fread(&G.rig.targetDist, 4, 1, f) == 1;

    for (int x = 0; x < MAP_W && ok; x++) {
        for (int z = 0; z < MAP_H && ok; z++) {
            Tile* t = &G.tiles[x][z];
            memset(t, 0, sizeof(*t));
            t->building = -1;
            ok = fread(&t->terrain, 1, 1, f) == 1 && fread(&t->way, 1, 1, f) == 1 &&
                 fread(&t->variant, 1, 1, f) == 1 && fread(&t->litter, 4, 1, f) == 1;
        }
    }

    int count = 0;
    ok = ok && fread(&count, 4, 1, f) == 1 && count >= 0 && count <= MAX_BUILDINGS;

    for (int i = 0; i < count && ok; i++) {
        unsigned char alive = 0;
        ok = fread(&alive, 1, 1, f) == 1;

        if (!ok || !alive) {
            G.buildings[i].alive = false;
            continue;
        }

        char id[128];
        ok = RStr(f, id, sizeof id);
        Building b;
        ok = ok && fread(&b, sizeof(b), 1, f) == 1;

        if (!ok) {
            break;
        }

        int def = DefFind(id);

        if (def < 0 && strchr(id, '/')) {
            def = DefCatalog(id);
        }

        if (def < 0) {
            G.buildings[i].alive = false;
            continue;
        }

        b.def = def;
        b.visitors = 0;
        b.workers = 0;
        G.buildings[i] = b;

        for (int x = 0; x < b.w; x++) {
            for (int z = 0; z < b.h; z++) {
                if (InBounds(b.x + x, b.z + z)) {
                    G.tiles[b.x + x][b.z + z].building = (int16_t)i;
                }
            }
        }
    }

    G.buildingCount = count;
    ok = ok && fread(G.citizens, sizeof(G.citizens), 1, f) == 1;
    ok = ok && fread(G.pets, sizeof(G.pets), 1, f) == 1;

    if (fread(&G.logCount, 4, 1, f) != 1 || fread(G.log, sizeof(G.log), 1, f) != 1) {
        G.logCount = 0;
    }

    fclose(f);

    if (!ok) {
        TraceLog(LOG_WARNING, "SAVE: corrupt save file");
        GameNew("Tinytopia", "BE", 1);
        return false;
    }
    /* rebuild derived state */
    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive) {
            continue;
        }

        if (c->state == CS_INSIDE && c->target >= 0 && G.buildings[c->target].alive) {
            G.buildings[c->target].visitors++;
        }

        if (c->state == CS_INSIDE && c->act == ACT_WORK && c->target >= 0) {
            G.buildings[c->target].workers++;
        }
    }

    WorldUpdateWayMasks();
    RecomputeEntrances();
    WorldUpdateFields();
    G.screen = SCREEN_GAME;
    return true;
}
