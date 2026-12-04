/*
 * Binary save files. Buildings are stored with their definition id so the
 * catalog can change between versions.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"

#define SAVE_MAGIC   0x504F5454u /* "TTOP" */
#define SAVE_VERSION 4           /* 2: town requests, 3: policies, 4: housing demand */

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
    fwrite(&G.town, sizeof(G.town), 1, f);
    fwrite(&G.policies, sizeof(G.policies), 1, f);
    fwrite(&G.housing, sizeof(G.housing), 1, f);
    bool ok = !ferror(f);

    if (fclose(f) != 0) {
        ok = false;
    }

    if (!ok) {
        TraceLog(LOG_WARNING, "SAVE: failed writing %s", path);
    }

    return ok;
}

static bool d_variantInvalid(int def, int variant) {
    return variant < 0 ||
           (DEFS[def].variantCount > 0 ? variant >= DEFS[def].variantCount : variant != 0);
}

static void Terminate(char* s, size_t n) {
    s[n - 1] = 0;
}

/* bools read raw from the file may hold any byte value */
static bool FixBool(bool* b) {
    unsigned char raw = 0;
    memcpy(&raw, b, 1);
    *b = raw != 0;
    return *b;
}

/* replace NaN/inf/out-of-range floats */
static void FixF(float* v, float lo, float hi, float def) {
    if (!isfinite(*v)) {
        *v = def;
    }

    if (*v < lo) {
        *v = lo;
    }

    if (*v > hi) {
        *v = hi;
    }
}

static void FixPos(Vector3* p) {
    FixF(&p->x, -2, MAP_W + 2, MAP_W * 0.5f);
    FixF(&p->y, -2, 10, 0);
    FixF(&p->z, -2, MAP_H + 2, MAP_H * 0.5f);
}

static bool ValidBuilding(int b) {
    return b >= 0 && b < G.buildingCount && G.buildings[b].alive;
}

/* Clamp / drop everything read verbatim from the file so a corrupt or
 * hand-edited save can't index outside arrays or reference dead objects. */
static void SanitizeLoaded(void) {
    for (int i = 0; i < MAX_CITIZENS; i++) {
        FixBool(&G.citizens[i].alive);
    }

    for (int i = 0; i < MAX_PETS; i++) {
        FixBool(&G.pets[i].alive);
    }

    Economy* e = &G.eco;
    FixBool(&e->halloween);
    FixBool(&e->festive);
    FixF(&e->money, -1e9f, 1e9f, 0);
    FixF(&e->taxRate, 0, 0.3f, 0.1f);
    FixF(&e->priceLevel, 0.5f, 2.0f, 1.0f);
    FixF(&e->rating, 0, 100, 50);
    FixF(&e->avgHappiness, 0, 100, 50);
    Terminate(e->townName, sizeof(e->townName));
    Terminate(e->flag, sizeof(e->flag));

    if (e->historyCount < 0) {
        e->historyCount = 0;
    }

    if (e->historyCount > 30) {
        e->historyCount = 30;
    }

    if (e->speed < 0 || e->speed > 3) {
        e->speed = 1;
    }

    if (e->dayIndex < 0 || e->dayIndex > 1000000) {
        e->dayIndex = 0;
    }

    if (!(e->minuteOfDay >= 0 && e->minuteOfDay < MINUTES_PER_DAY)) {
        e->minuteOfDay = 7 * 60;
    }

    if (e->rank < 0) {
        e->rank = 0;
    }

    if (e->rank > 5) {
        e->rank = 5;
    }

    if ((int)G.season < SEASON_SPRING || (int)G.season > SEASON_WINTER) {
        G.season = (Season)((e->dayIndex / DAYS_PER_SEASON) % 4);
    }

    if (G.logCount < 0 || G.logCount > MAX_LOG) {
        G.logCount = 0;
    }

    if (G.town.type < REQ_NONE || G.town.type >= REQ_TYPE_COUNT || G.town.param < 0 ||
        G.town.param >= NEED_COUNT + 6 || G.town.askerIdx >= MAX_CITIZENS) {
        RequestsReset();
    }

    G.town.asker[sizeof G.town.asker - 1] = 0;
    G.town.text[sizeof G.town.text - 1] = 0;

    for (int i = 0; i < MAX_LOG; i++) {
        Terminate(G.log[i], sizeof(G.log[i]));
    }

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!FixBool(&c->alive)) {
            continue;
        }

        FixBool(&c->wheelchair);
        FixBool(&c->glasses);
        FixPos(&c->pos);
        FixF(&c->yaw, -1e4f, 1e4f, 0);
        FixF(&c->speed, 0, 10, 1);

        for (int n = 0; n < NEED_COUNT; n++) {
            FixF(&c->needs[n], 0, 100, 50);
        }

        FixF(&c->happiness, 0, 100, 50);
        FixF(&c->money, -1e7f, 1e7f, 0);
        FixF(&c->age, 0, 200, 30);
        FixF(&c->stateTimer, -1e6f, 1e6f, 1);
        FixF(&c->emoteTimer, -1e6f, 1e6f, 0);
        FixF(&c->thoughtTimer, -1e6f, 1e6f, 0);

        if (c->grief < 0 || c->grief > 100000) {
            c->grief = 0;
        }

        if (c->moodBonusTimer < 0 || c->moodBonusTimer > 100000) {
            c->moodBonusTimer = 0;
        }

        if (c->npc < 0 || c->npc > 2) {
            c->npc = 0;
        }

        Terminate(c->name, sizeof(c->name));
        Terminate(c->flag, sizeof(c->flag));
        Terminate(c->thought, sizeof(c->thought));

        if (c->model < 0 || c->model >= CitizenModelCount()) {
            c->model = 0;
        }

        for (int t = 0; t < 2; t++) {
            if (c->traits[t] < 0 || c->traits[t] >= TRAIT_COUNT) {
                c->traits[t] = 0;
            }
        }

        if (c->home != -1 && !ValidBuilding(c->home)) {
            c->home = -1;
        }

        if (c->job != -1 && !ValidBuilding(c->job)) {
            c->job = -1;
        }

        if ((int)c->state < CS_HOME || (int)c->state > CS_ARRIVING) {
            c->state = CS_IDLE;
        }

        if ((int)c->act < ACT_NONE || (int)c->act > ACT_LEAVE_TOWN) {
            c->act = ACT_NONE;
        }

        if ((int)c->emote < EMO_NONE || (int)c->emote >= EMO_COUNT) {
            c->emote = EMO_NONE;
        }

        if (c->target != -1 && !ValidBuilding(c->target)) {
            c->target = -1;
            c->pathLen = 0;
        }

        if (c->target < 0 && (c->state == CS_INSIDE || c->state == CS_HOME)) {
            c->state = CS_IDLE;
            c->stateTimer = 1;
        }

        if (c->pathLen < 0 || c->pathLen > MAX_PATH) {
            c->pathLen = 0;
        }

        for (int k = 0; k < c->pathLen; k++) {
            if (c->path[k] < 0 || c->path[k] >= MAP_W * MAP_H) {
                c->pathLen = 0;
                break;
            }
        }

        if (c->pathPos < 0 || c->pathPos > c->pathLen) {
            c->pathPos = c->pathLen;
        }

        if (c->partner != -1 && (c->partner < 0 || c->partner >= MAX_CITIZENS || c->partner == i ||
                                 !G.citizens[c->partner].alive)) {
            c->partner = -1;
        }

        if (c->friendCount < 0) {
            c->friendCount = 0;
        }

        if (c->friendCount > MAX_FRIENDS) {
            c->friendCount = MAX_FRIENDS;
        }

        for (int f = 0; f < c->friendCount;) {
            int o = c->friends[f];

            if (o < 0 || o >= MAX_CITIZENS || o == i || !G.citizens[o].alive) {
                c->friends[f] = c->friends[--c->friendCount];
            } else {
                f++;
            }
        }

        if (c->pet != -1 && (c->pet < 0 || c->pet >= MAX_PETS || !G.pets[c->pet].alive ||
                             G.pets[c->pet].owner != i)) {
            c->pet = -1;
        }
    }

    for (int i = 0; i < MAX_PETS; i++) {
        Pet* p = &G.pets[i];

        if (!FixBool(&p->alive)) {
            continue;
        }

        FixPos(&p->pos);
        FixPos(&p->goal);
        FixF(&p->yaw, -1e4f, 1e4f, 0);
        FixF(&p->hop, -1e4f, 1e4f, 0);
        FixF(&p->timer, -1e6f, 1e6f, 0);

        if (p->model < 0) {
            p->model = 0;
        }

        if (p->owner >= 0) {
            if (p->owner >= MAX_CITIZENS || !G.citizens[p->owner].alive ||
                G.citizens[p->owner].pet != i) {
                p->alive = false;
            }
        } else {
            p->owner = -1;

            if (p->home != -1 && !ValidBuilding(p->home)) {
                p->alive = false;
            }
        }
    }
}

bool LoadGame(const char* path) {
    FILE* f = fopen(path, "rb");

    if (!f) {
        return false;
    }

    unsigned magic = 0, ver = 0;

    if (fread(&magic, 4, 1, f) != 1 || fread(&ver, 4, 1, f) != 1 || magic != SAVE_MAGIC ||
        ver < 1 || ver > SAVE_VERSION) {
        fclose(f);
        return false;
    }
    /* keep the current game so a corrupt file doesn't wipe it */
    static Game s_backup;
    memcpy(&s_backup, &G, sizeof(G));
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
            if (t->terrain > TERRAIN_WATER) {
                t->terrain = TERRAIN_GRASS;
            }

            if (t->way > WAY_PATH) {
                t->way = WAY_NONE;
            }

            if (!(t->litter >= 0)) {
                t->litter = 0;
            }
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
        b.alive = true;
        b.rot &= 3;

        /* the footprint comes from the (possibly changed) definition, and must
         * lie on the map without overlapping an earlier building */
        FootprintSize(def, b.rot, &b.w, &b.h);
        bool fits = true;

        for (int x = 0; x < b.w && fits; x++) {
            for (int z = 0; z < b.h && fits; z++) {
                Tile* t = TileAt(b.x + x, b.z + z);

                if (!t || t->building >= 0) {
                    fits = false;
                }
            }
        }

        if (!fits) {
            G.buildings[i].alive = false;
            continue;
        }

        if (d_variantInvalid(def, b.variant)) {
            b.variant = 0;
        }

        b.name[sizeof(b.name) - 1] = 0;
        FixF(&b.built, 0, 1, 1);
        FixF(&b.onFire, 0, 1e4f, 0);
        FixF(&b.rating, 0, 100, 70);
        FixF(&b.animT, 0, 1e6f, 0);

        if (b.residents < 0 || b.residents > 100000) {
            b.residents = 0;
        }

        b.visitors = 0;
        b.workers = 0;
        G.buildings[i] = b;

        for (int x = 0; x < b.w; x++) {
            for (int z = 0; z < b.h; z++) {
                G.tiles[b.x + x][b.z + z].building = (int16_t)i;
            }
        }
    }

    G.buildingCount = ok ? count : 0;
    ok = ok && fread(G.citizens, sizeof(G.citizens), 1, f) == 1;
    ok = ok && fread(G.pets, sizeof(G.pets), 1, f) == 1;

    if (fread(&G.logCount, 4, 1, f) != 1 || fread(G.log, sizeof(G.log), 1, f) != 1) {
        G.logCount = 0;
    }

    /* version 1 saves have no requests: start fresh (GameNew reset them) */
    if (ver >= 2 && fread(&G.town, sizeof(G.town), 1, f) != 1) {
        RequestsReset();
    }

    /* version 3 adds policies; older saves start with none (GameNew cleared them) */
    if (ver >= 3 && fread(&G.policies, sizeof(G.policies), 1, f) != 1) {
        G.policies = 0;
    }

    G.policies &= (1u << POLICY_COUNT) - 1;

    /* version 4 adds the housing waiting list; older saves start with an empty one */
    if (ver >= 4 && fread(&G.housing, sizeof(G.housing), 1, f) != 1) {
        memset(&G.housing, 0, sizeof(G.housing));
    }

    if (!(G.housing.waiting >= 0 && G.housing.waiting <= MAX_CITIZENS)) {
        G.housing.waiting = 0;
    }

    fclose(f);

    if (!ok) {
        TraceLog(LOG_WARNING, "SAVE: corrupt save file");
        memcpy(&G, &s_backup, sizeof(G));
        return false;
    }

    SanitizeLoaded();
    memset(G.notes, 0, sizeof(G.notes)); /* drop GameNew's welcome message */
    /* rebuild derived state */
    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive) {
            continue;
        }

        if (c->state == CS_INSIDE && ValidBuilding(c->target)) {
            G.buildings[c->target].visitors++;

            if (c->act == ACT_WORK) {
                G.buildings[c->target].workers++;
            }
        }
    }

    WorldUpdateWayMasks();
    RecomputeEntrances();
    WorldUpdateFields();
    CitizensResetClock();
    G.screen = SCREEN_GAME;
    return true;
}
