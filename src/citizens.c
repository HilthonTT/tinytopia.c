/*
 * Citizens: needs, feelings, traits, schedules, friendships, pets, life &
 * death.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

/* ------------------------------------------------------------------ */
/* Models                                                               */
/* ------------------------------------------------------------------ */
static const char* s_citizenModels[] = {
    "characters/character-male-a",
    "characters/character-male-b",
    "characters/character-male-c",
    "characters/character-male-d",
    "characters/character-male-e",
    "characters/character-male-f",
    "characters/character-male-g",
    "characters/character-female-a",
    "characters/character-female-b",
    "characters/character-female-c",
    "characters/character-female-d",
    "characters/character-female-e",
    "characters/character-female-f",
    "skate/character-skate-boy",
    "skate/character-skate-girl",
    "arcade/character-gamer",
    "forest/character-archer",
    "dungeon/character-human",
    "arcade/character-employee",
    /* special */
    "characters/character-robot",
    "characters/character-raider",
    "characters/character-alien",
    "characters/character-worker",
    "characters/character-zombie",
};
#define CM_COUNT  ((int)(sizeof(s_citizenModels) / sizeof(s_citizenModels[0])))
#define CM_NORMAL 19
#define CM_ROBOT  19
#define CM_RAIDER 20
#define CM_ALIEN  21
#define CM_WORKER 22
#define CM_ZOMBIE 23

enum {
    AS_IDLE,
    AS_WALK,
    AS_SPRINT,
    AS_SIT,
    AS_WC_MOVE,
    AS_WC_SIT,
    AS_YES,
    AS_NO,
    AS_INTERACT,
    AS_COUNT
};

static const char* s_animNames[AS_COUNT] = {
    "idle",           "walk",      "sprint",   "sit",           "wheelchair-move-forward",
    "wheelchair-sit", "emote-yes", "emote-no", "interact-right"};

static int s_modelIds[CM_COUNT];
static int s_animIdx[CM_COUNT][AS_COUNT];
static bool s_modelsReady;
static int s_wheelchairModel, s_glassesModel, s_sunglassesModel, s_caneModel, s_luggageModel;

static void EnsureModels(void) {
    if (s_modelsReady) {
        return;
    }

    for (int i = 0; i < CM_COUNT; i++) {
        s_modelIds[i] = ModelFind(s_citizenModels[i]);

        for (int a = 0; a < AS_COUNT; a++) {
            s_animIdx[i][a] = ModelAnimIndex(s_modelIds[i], s_animNames[a]);

            if (s_animIdx[i][a] < 0) {
                s_animIdx[i][a] = ModelAnimIndex(s_modelIds[i], a == AS_SPRINT ? "run" : "idle");
            }
        }
    }

    s_wheelchairModel = ModelFind("characters/wheelchair");
    s_glassesModel = ModelFind("characters/aid-glasses");
    s_sunglassesModel = ModelFind("characters/aid-sunglasses");
    s_caneModel = ModelFind("characters/aid-cane");
    s_luggageModel = ModelFind("characters/item-luggage");
    s_modelsReady = true;
}

int CitizenModelCount(void) {
    return CM_COUNT;
}

int CitizenModelId(int i) {
    EnsureModels();

    if (i < 0 || i >= CM_COUNT) {
        return -1;
    }

    return s_modelIds[i];
}

/* ------------------------------------------------------------------ */
/* Names                                                                */
/* ------------------------------------------------------------------ */
static const char* s_first[] = {
    "Ada",  "Ben",  "Cleo",  "Dev",  "Eli",   "Fay",   "Gus",   "Hana",  "Ivo",   "Juno",
    "Kai",  "Lena", "Milo",  "Nia",  "Otis",  "Pia",   "Quinn", "Rosa",  "Sami",  "Tess",
    "Umar", "Vera", "Wim",   "Xena", "Yara",  "Zeke",  "Lotte", "Jules", "Anouk", "Bram",
    "Mira", "Noor", "Theo",  "Lia",  "Finn",  "Emma",  "Lars",  "Sofia", "Ravi",  "Mei",
    "Kofi", "Ines", "Oskar", "Aiko", "Diego", "Freya", "Hugo",  "Amara", "Leo",   "Nora"};
static const char* s_last[] = {"Pebble", "Brook",  "Hill",    "Maple", "Stone",  "Field",
                               "Bright", "Wood",   "Fox",     "Lark",  "Moss",   "Rivers",
                               "Kettle", "Button", "Sparrow", "Clay",  "Meadow", "Frost",
                               "Honey",  "Willow", "Ember",   "Gale"};
static const char* s_flags[] = {"BE", "NL", "FR", "DE", "GB", "US", "CA", "JP", "BR", "IN", "ES",
                                "IT", "SE", "NO", "MX", "KR", "AU", "NG", "KE", "EG", "AR", "PT",
                                "PL", "IE", "CH", "AT", "DK", "FI", "ZA", "CN", "TR", "GR"};

/* ------------------------------------------------------------------ */
/* Helpers                                                              */
/* ------------------------------------------------------------------ */
static bool HasTrait(const Citizen* c, int t) {
    return c->traits[0] == t || c->traits[1] == t;
}

static float Hour(void) {
    return G.eco.minuteOfDay / 60.0f;
}

static int CitizenIndex(const Citizen* c) {
    return (int)(c - G.citizens);
}

/* ------------------------------------------------------------------ */
/* Variety: citizens remember the last few kinds of place they visited. */
/* Going to the same kind of place again restores less, so a town needs */
/* a mix of venues, not just more of the same one. Not saved: it is     */
/* short-term memory and refills within a day.                          */
/* ------------------------------------------------------------------ */
#define RECENT_N 5
static short s_recent[MAX_CITIZENS][RECENT_N]; /* def + 1, 0 = empty, [0] = newest */

/* toilets and the like are a chore, nobody tires of them */
static bool VarietyMatters(const BuildingDef* d) {
    return d->gain[NEED_FUN] + d->gain[NEED_SOCIAL] + d->gain[NEED_SHOPPING] +
               d->gain[NEED_HUNGER] >
           d->gain[NEED_HYGIENE];
}

static int RecentCount(const Citizen* c, int def) {
    int n = 0;

    for (int i = 0; i < RECENT_N; i++) {
        n += s_recent[CitizenIndex(c)][i] == def + 1;
    }

    return n;
}

/* 1.0 for something new, then 0.74, 0.59, 0.49 ... */
static float Novelty(const Citizen* c, const BuildingDef* d) {
    if (!VarietyMatters(d)) {
        return 1.0f;
    }

    return 1.0f / (1.0f + 0.35f * RecentCount(c, (int)(d - DEFS)));
}

static void RememberVisit(const Citizen* c, const BuildingDef* d) {
    if (!VarietyMatters(d)) {
        return;
    }

    short* r = s_recent[CitizenIndex(c)];
    memmove(r + 1, r, sizeof(short) * (RECENT_N - 1));
    r[0] = (short)((d - DEFS) + 1);
}

/* how much of a need a visit restores, after boredom from repeat visits */
static float NoveltyFor(NeedType n, float novelty) {
    switch (n) {
        case NEED_FUN:
        case NEED_SOCIAL:
        case NEED_SHOPPING:
            return novelty;
        case NEED_HUNGER:
            return 0.5f + 0.5f * novelty; /* the same lunch is dull, but still lunch */
        default:
            return 1.0f;
    }
}

/* Step out of the building the citizen is currently in (home or venue):
 * release the visitor/worker slot, move to the door and become idle. */
static void ExitBuilding(Citizen* c) {
    if (c->state != CS_HOME && c->state != CS_INSIDE) {
        return;
    }

    if (c->target >= 0 && G.buildings[c->target].alive) {
        Building* b = &G.buildings[c->target];

        if (c->state == CS_INSIDE) {
            if (b->visitors > 0) {
                b->visitors--;
            }

            if (c->act == ACT_WORK && b->workers > 0) {
                b->workers--;
            }
        }

        c->pos = BuildingDoor(b);
    }

    c->state = CS_IDLE;
}

/* Whole minutes elapsed this frame, rounding the fraction stochastically so
 * integer minute counters decay at the right rate on average. */
static int MinutesElapsed(float dtMin) {
    if (dtMin <= 0) {
        return 0;
    }

    int m = (int)dtMin;

    if (RandF() < dtMin - (float)m) {
        m++;
    }

    return m;
}

void CitizenThink(Citizen* c, const char* text, Emote e) {
    if (text && text[0]) {
        snprintf(c->thought, sizeof(c->thought), "%s", text);
        c->thoughtTimer = 240;
    }

    if (e != EMO_NONE) {
        c->emote = e;
        c->emoteTimer = 4.0f;
    }
}

const char* ActivityName(Activity a) {
    static const char* n[] = {"Idle",        "Going home", "Sleeping",        "Working",
                              "Eating",      "Having fun", "Socialising",     "Using the toilet",
                              "Shopping",    "Strolling",  "Seeing a doctor", "Adopting a pet",
                              "Leaving town"};
    if ((int)a < 0 || (int)a >= (int)(sizeof(n) / sizeof(n[0]))) {
        return "?";
    }

    return n[a];
}

static void TileOf(const Citizen* c, int* x, int* z) {
    if ((c->state == CS_HOME || c->state == CS_INSIDE) && c->target >= 0 &&
        G.buildings[c->target].alive) {
        const Building* b = &G.buildings[c->target];

        if (b->entX >= 0) {
            *x = b->entX;
            *z = b->entZ;
            return;
        }
    }
    *x = (int)floorf(c->pos.x);
    *z = (int)floorf(c->pos.z);
}

static bool BuildingWorks(const Building* b) {
    return b->alive && b->built >= 1.0f && b->onFire <= 0 && b->entX >= 0;
}

static int JobCount(int b) {
    int n = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        if (G.citizens[i].alive && G.citizens[i].job == b) {
            n++;
        }
    }

    return n;
}

static int ResidentCount(int b) {
    int n = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        if (G.citizens[i].alive && G.citizens[i].npc == 0 && G.citizens[i].home == b) {
            n++;
        }
    }

    return n;
}

/* Residents per home, refreshed hourly (and on move-outs) so per-frame code
 * can ask whether a home is crowded without scanning every citizen. */
static int s_homeCount[MAX_BUILDINGS];

static bool IsHome(const Building* b) {
    return BuildingWorks(b) && DEFS[b->def].kind == KIND_HOME;
}

static bool HomeCrowded(int b) {
    return b >= 0 && s_homeCount[b] > DEFS[G.buildings[b].def].capacity;
}

static void CountHomes(void) {
    memset(s_homeCount, 0, sizeof(s_homeCount));

    for (int i = 0; i < MAX_CITIZENS; i++) {
        const Citizen* c = &G.citizens[i];

        if (c->alive && c->npc == 0 && c->home >= 0 && c->home < MAX_BUILDINGS) {
            s_homeCount[c->home]++;
        }
    }
}

/* The free home nearest to building `from`, or -1. */
static int NearestFreeHome(int from) {
    const Building* o = &G.buildings[from];
    int best = -1;
    int bd = 1 << 30;

    for (int i = 0; i < G.buildingCount; i++) {
        const Building* b = &G.buildings[i];

        if (i == from || !IsHome(b) || s_homeCount[i] >= DEFS[b->def].capacity) {
            continue;
        }

        int d = abs(b->x - o->x) + abs(b->z - o->z);

        if (d < bd) {
            bd = d;
            best = i;
        }
    }

    return best;
}

static int HomeOverflow(int b) {
    int over = b >= 0 ? s_homeCount[b] - DEFS[G.buildings[b].def].capacity : 0;
    return over > 0 ? over : 0;
}

/* Single adults in a crowded home want a place of their own. */
static bool WantsOwnHome(const Citizen* c) {
    return c->alive && c->npc == 0 && c->age >= 18 && c->partner < 0 && HomeCrowded(c->home);
}

/* Hourly: refresh the housing numbers; in the morning, single adults leave
 * crowded homes for a free one if there is any. */
static void HousingHourly(int hour) {
    CountHomes();
    Housing* h = &G.housing;
    h->crowded = 0;
    h->freeBeds = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        const Building* b = &G.buildings[i];

        if (!IsHome(b)) {
            continue;
        }

        int cap = DEFS[b->def].capacity;
        h->crowded += s_homeCount[i] > cap;
        h->freeBeds += s_homeCount[i] < cap ? cap - s_homeCount[i] : 0;
    }

    /* only as many people want out of a home as it is over capacity */
    static int wanting[MAX_BUILDINGS];
    memset(wanting, 0, sizeof(wanting));
    h->wantOwn = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!WantsOwnHome(c) || wanting[c->home] >= HomeOverflow(c->home)) {
            continue;
        }

        if (hour == 9 && RandF() < 0.5f) {
            int to = NearestFreeHome(c->home);

            if (to >= 0) {
                int from = c->home;
                s_homeCount[from]--;
                s_homeCount[to]++;
                h->freeBeds--;
                h->crowded -= !HomeCrowded(from);
                c->home = to;
                CitizenThink(c, "Finally, a place of my own!", EMO_STAR);
                Notify(TextFormat("%s moved out of a crowded %s into %s.", c->name,
                                  G.buildings[from].name, G.buildings[to].name),
                       EMO_HAPPY, LIME, to, i);
                LogEvent("%s moved into a place of their own", c->name);
                continue;
            }

            CitizenThink(c, "I need my own place, but there are no free homes!", EMO_SAD);
        }

        wanting[c->home]++;
        h->wantOwn++;
    }
}

Vector3 CitizenHeadPos(const Citizen* c) {
    float s = c->age < 16 ? 0.3f : 0.42f;
    return (Vector3){c->pos.x, c->pos.y + 0.75f * s / 0.42f * 0.42f + 0.1f, c->pos.z};
}

/* ------------------------------------------------------------------ */
/* Spawning                                                             */
/* ------------------------------------------------------------------ */
static int FreeSlot(void) {
    for (int i = 0; i < MAX_CITIZENS; i++) {
        if (!G.citizens[i].alive) {
            return i;
        }
    }

    return -1;
}

static void InitCitizen(Citizen* c) {
    memset(c, 0, sizeof(*c));
    memset(s_recent[CitizenIndex(c)], 0, sizeof(s_recent[0]));
    c->alive = true;
    snprintf(c->name, sizeof(c->name), "%s %s", s_first[RandInt(0, 49)], s_last[RandInt(0, 21)]);
    snprintf(c->flag, sizeof(c->flag), "%s",
             s_flags[RandInt(0, (int)(sizeof(s_flags) / sizeof(s_flags[0])) - 1)]);
    c->model = RandInt(0, CM_NORMAL - 1);
    c->traits[0] = RandInt(0, TRAIT_COUNT - 1);

    do {
        c->traits[1] = RandInt(0, TRAIT_COUNT - 1);
    } while (c->traits[1] == c->traits[0] ||
             (c->traits[0] == TRAIT_LONER && c->traits[1] == TRAIT_SOCIAL_BUTTERFLY) ||
             (c->traits[1] == TRAIT_LONER && c->traits[0] == TRAIT_SOCIAL_BUTTERFLY));
    for (int n = 0; n < NEED_COUNT; n++) {
        c->needs[n] = RandRange(55, 90);
    }

    c->happiness = 65;
    c->money = RandRange(150, 600);
    c->age = RandRange(19, 64);
    c->home = c->job = c->target = -1;
    c->partner = -1;
    c->pet = -1;
    c->speed = RandRange(0.85f, 1.15f);
    c->lane = RandRange(0.24f, 0.36f);
    c->wheelchair = RandF() < 0.06f;
    c->glasses = RandF() < 0.18f;
    c->id = (unsigned)G.eco.nextCitizenId++;
    c->yaw = RandRange(0, 360);
}

int CitizenSpawn(int home, bool arriving) {
    EnsureModels();
    int i = FreeSlot();

    if (i < 0) {
        return -1;
    }

    Citizen* c = &G.citizens[i];
    InitCitizen(c);
    c->home = home;
    const Building* hb = home >= 0 ? &G.buildings[home] : NULL;

    if (hb && strcmp(DEFS[hb->def].id, "habitat") == 0 && RandF() < 0.4f) {
        c->model = CM_ROBOT;
    }

    int ex, ez;

    if (arriving && RoadEdgeTile(&ex, &ez) && hb && hb->entX >= 0) {
        c->pos = TileCenter(ex, ez);
        c->pathLen = FindPath(ex, ez, hb->entX, hb->entZ, c->path, MAX_PATH, false);

        if (c->pathLen > 0) {
            c->state = CS_ARRIVING;
            c->act = ACT_GO_HOME;
            c->target = home;
            c->pathPos = 0;
            CitizenThink(c, "A new start in a new town!", EMO_EXCLAIM);
            return i;
        }
    }
    /* start inside home */
    c->state = CS_HOME;
    c->target = home;
    c->stateTimer = RandRange(5, 60);

    if (hb) {
        c->pos = BuildingDoor(hb);
    }

    return i;
}

void CitizenRemove(int idx, const char* reason) {
    Citizen* c = &G.citizens[idx];

    if (!c->alive) {
        return;
    }

    ExitBuilding(c);

    if (c->pet >= 0 && c->pet < MAX_PETS && G.pets[c->pet].alive) {
        G.pets[c->pet].alive = false;
    }

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* o = &G.citizens[i];

        if (!o->alive || i == idx) {
            continue;
        }

        if (o->partner == idx) {
            o->partner = -1;
        }

        for (int f = 0; f < o->friendCount; f++) {
            if (o->friends[f] == idx) {
                o->friends[f] = o->friends[--o->friendCount];
                break;
            }
        }
    }

    if (reason && c->npc == 0) {
        LogEvent("%s %s", c->name, reason);
    }

    c->alive = false;

    for (int n = 0; n < MAX_NOTES; n++) {
        if (G.notes[n].focusCitizen == idx) {
            G.notes[n].focusCitizen = -1; /* the slot may be reused by someone else */
        }
    }

    if (G.ui.selectedCitizen == idx) {
        G.ui.selectedCitizen = -1;
    }
}

void CitizensOnBuildingRemoved(int b) {
    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive) {
            continue;
        }

        if (c->job == b) {
            c->job = -1;
            CitizenThink(c, "My workplace is gone... I need a new job.", EMO_SAD);
        }

        if (c->home == b) {
            c->home = -1;
            CitizenThink(c, "They demolished my home!", EMO_ANGRY);
            c->happiness -= 20;
        }

        if (c->target == b) {
            if (c->state == CS_INSIDE || c->state == CS_HOME) {
                c->state = CS_IDLE;
                c->stateTimer = 1;
            }

            c->target = -1;
            c->pathLen = 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Choosing what to do                                                  */
/* ------------------------------------------------------------------ */
static float TraitAffinity(const Citizen* c, const BuildingDef* d) {
    float a = 1.0f;
    unsigned t = d->tags;

    if ((t & TAG_THRILL) && HasTrait(c, TRAIT_THRILL_SEEKER)) {
        a += 0.8f;
    }

    if ((t & TAG_FOOD) && HasTrait(c, TRAIT_FOODIE)) {
        a += 0.6f;
    }

    if ((t & TAG_NATURE) && HasTrait(c, TRAIT_NATURE_LOVER)) {
        a += 0.7f;
    }

    if ((t & TAG_SOCIAL) && HasTrait(c, TRAIT_SOCIAL_BUTTERFLY)) {
        a += 0.5f;
    }

    if ((t & TAG_SOCIAL) && HasTrait(c, TRAIT_LONER)) {
        a -= 0.4f;
    }

    if ((t & TAG_SPOOKY) && HasTrait(c, TRAIT_SPOOKY)) {
        a += 0.9f;
    }

    if ((t & TAG_GEEK) && HasTrait(c, TRAIT_GEEK)) {
        a += 0.8f;
    }

    if ((t & TAG_SPORT) && HasTrait(c, TRAIT_ATHLETIC)) {
        a += 0.8f;
    }

    if ((t & TAG_ANIMAL) && HasTrait(c, TRAIT_ANIMAL_LOVER)) {
        a += 0.9f;
    }

    if ((t & TAG_SHOP) && HasTrait(c, TRAIT_SHOPAHOLIC)) {
        a += 0.7f;
    }

    if ((t & TAG_FESTIVE) && G.season == SEASON_WINTER) {
        a += 0.6f;
    }

    if ((t & TAG_SPOOKY) && G.season == SEASON_AUTUMN) {
        a += 0.3f;
    }

    if ((t & TAG_SPOOKY) && IsNight()) {
        a += 0.3f;
    }

    if ((t & TAG_WATER) && G.season == SEASON_SUMMER) {
        a += 0.4f;
    }

    if (c->age < 16 && (t & (TAG_SPORT | TAG_THRILL | TAG_ANIMAL))) {
        a += 0.4f;
    }

    return a;
}

static float PriceOf(const BuildingDef* d) {
    return d->price * G.eco.priceLevel *
           (G.season == SEASON_WINTER && (d->tags & TAG_FESTIVE) ? 1.2f : 1.0f);
}

/* Find the best venue for a need. Returns building index or -1. */
static int FindVenue(Citizen* c, NeedType need, int* outCount) {
    int cx, cz;
    TileOf(c, &cx, &cz);
    int best = -1;
    float bestScore = -1e9f;
    int count = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];

        if (d->gain[need] <= 0) {
            continue;
        }

        if (d->kind != KIND_SHOP && d->kind != KIND_VENUE) {
            continue;
        }

        count++;

        if (!BuildingWorks(b)) {
            continue;
        }

        if (b->visitors >= d->capacity) {
            continue;
        }

        float price = PriceOf(d);

        if (price > c->money) {
            continue;
        }

        float dist = fabsf((float)(b->entX - cx)) + fabsf((float)(b->entZ - cz));
        float score = d->gain[need] * NoveltyFor(need, Novelty(c, d)) * TraitAffinity(c, d) *
                      (0.6f + b->rating / 250.0f);
        score -= dist * 1.2f;
        score -= price * (HasTrait(c, TRAIT_FRUGAL) ? 1.2f : 0.35f);

        if (b->visitors > d->capacity * 0.7f && HasTrait(c, TRAIT_LONER)) {
            score -= 20;
        }

        score += RandRange(-12, 12);

        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }

    if (outCount) {
        *outCount = count;
    }

    return best;
}

static bool GoTo(Citizen* c, int building, Activity act) {
    if (building < 0 || building >= G.buildingCount) {
        return false;
    }

    Building* b = &G.buildings[building];

    if (!b->alive || b->entX < 0) {
        return false;
    }

    int cx, cz;
    TileOf(c, &cx, &cz);

    if (!IsWalkable(cx, cz)) {
        /* standing off-road (e.g. spawned at a door): snap to nearest walkable */
        int bx = -1, bz = -1, bd = 999;

        for (int x = cx - 3; x <= cx + 3; x++) {
            for (int z = cz - 3; z <= cz + 3; z++) {
                if (IsWalkable(x, z) && abs(x - cx) + abs(z - cz) < bd) {
                    bd = abs(x - cx) + abs(z - cz);
                    bx = x;
                    bz = z;
                }
            }
        }

        if (bx < 0) {
            return false;
        }

        cx = bx;
        cz = bz;
    }

    int len = FindPath(cx, cz, b->entX, b->entZ, c->path, MAX_PATH, false);

    if (len <= 0) {
        return false;
    }

    ExitBuilding(c);
    c->pathLen = len;
    c->pathPos = 0;
    c->target = building;
    c->act = act;
    c->state = CS_WALKING;
    return true;
}

static void Wander(Citizen* c) {
    int cx, cz;
    TileOf(c, &cx, &cz);

    for (int tries = 0; tries < 12; tries++) {
        int tx = cx + RandInt(-8, 8), tz = cz + RandInt(-8, 8);

        if (!IsWalkable(tx, tz)) {
            continue;
        }

        int len = FindPath(cx, cz, tx, tz, c->path, MAX_PATH, false);

        if (len > 0) {
            ExitBuilding(c);
            c->pathLen = len;
            c->pathPos = 0;
            c->target = -1;
            c->act = ACT_STROLL;
            c->state = CS_WALKING;
            return;
        }
    }

    ExitBuilding(c);
    c->state = CS_IDLE;
    c->stateTimer = RandRange(10, 30);
}

static const char* NoVenueThought(NeedType n) {
    switch (n) {
        case NEED_HUNGER:
            return "I'm starving and there's nowhere to eat!";
        case NEED_FUN:
            return "This town is so boring...";
        case NEED_SOCIAL:
            return "I wish there was a place to hang out.";
        case NEED_HYGIENE:
            return "I really need a toilet!";
        case NEED_SHOPPING:
            return "No shops? Seriously?";
        case NEED_COMFORT:
            return "I need some peace and nature.";
        default:
            return "Hmm...";
    }
}

static Emote NeedEmote(NeedType n) {
    switch (n) {
        case NEED_HUNGER:
            return EMO_EXCLAIM;
        case NEED_FUN:
            return EMO_DOTS;
        case NEED_SOCIAL:
            return EMO_QUESTION;
        case NEED_HYGIENE:
            return EMO_DROP;
        case NEED_SHOPPING:
            return EMO_CASH;
        default:
            return EMO_CLOUD;
    }
}

static Activity NeedActivity(NeedType n) {
    switch (n) {
        case NEED_HUNGER:
            return ACT_EAT;
        case NEED_FUN:
            return ACT_FUN;
        case NEED_SOCIAL:
            return ACT_SOCIAL;
        case NEED_HYGIENE:
            return ACT_TOILET;
        case NEED_SHOPPING:
            return ACT_SHOP;
        default:
            return ACT_STROLL;
    }
}

static int FindService(Citizen* c, ServiceType s) {
    int cx, cz;
    TileOf(c, &cx, &cz);
    int best = -1;
    float bd = 1e9f;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!BuildingWorks(b) || DEFS[b->def].service != s) {
            continue;
        }

        float d = fabsf((float)(b->entX - cx)) + fabsf((float)(b->entZ - cz));

        if (d < bd) {
            bd = d;
            best = i;
        }
    }

    return best;
}

static void Decide(Citizen* c) {
    float h = Hour();
    bool owl = HasTrait(c, TRAIT_NIGHT_OWL);
    float sleepStart = owl ? 24.5f : 22.0f, wakeUp = owl ? 9.0f : 6.5f;

    if (HasTrait(c, TRAIT_LAZY)) {
        wakeUp += 1.0f;
    }

    bool sleepTime = (h >= sleepStart - 24 && h < wakeUp) || h >= sleepStart;

    /* raiders and tourists have simple scripts */
    if (c->npc == 1 || c->npc == 2) {
        if (c->act == ACT_LEAVE_TOWN) {
            return;
        }

        int ex, ez;

        if (c->visits >= (c->npc == 1 ? 1 : 3) || !RoadEdgeTile(&ex, &ez)) {
            goto leave;
        }

        int v = FindVenue(c, c->npc == 1 ? NEED_SHOPPING : NEED_FUN, NULL);

        if (v >= 0 && GoTo(c, v, c->npc == 1 ? ACT_SHOP : ACT_FUN)) {
            return;
        }
    leave:
        if (RoadEdgeTile(&ex, &ez)) {
            int cx, cz;
            TileOf(c, &cx, &cz);
            ExitBuilding(c);
            int len = FindPath(cx, cz, ex, ez, c->path, MAX_PATH, false);

            if (len > 0) {
                c->pathLen = len;
                c->pathPos = 0;
                c->state = CS_WALKING;
                c->act = ACT_LEAVE_TOWN;
                c->target = -1;
                return;
            }
        }

        CitizenRemove(CitizenIndex(c), NULL);
        return;
    }

    /* homeless: look for a home or leave */
    if (c->home < 0) {
        for (int i = 0; i < G.buildingCount; i++) {
            Building* b = &G.buildings[i];

            if (BuildingWorks(b) && DEFS[b->def].kind == KIND_HOME &&
                ResidentCount(i) < DEFS[b->def].capacity) {
                c->home = i;
                CitizenThink(c, "Found a new place to live!", EMO_HAPPY);
                break;
            }
        }

        if (c->home < 0) {
            c->unhappyMinutes += 20;
            CitizenThink(c, "I have nowhere to live...", EMO_SAD);
        }
    }

    /* sick: visit the clinic */
    if (c->sickness > 0) {
        int cl = FindService(c, SERVICE_HEALTH);

        if (cl >= 0 && GoTo(c, cl, ACT_CLINIC)) {
            CitizenThink(c, "I feel awful, off to the doctor.", EMO_SWIRL);
            return;
        }
    }

    /* sleep */
    if (sleepTime && c->home >= 0 && c->needs[NEED_ENERGY] < 85) {
        if (c->state == CS_HOME && c->target == c->home) {
            c->act = ACT_SLEEP;
            c->stateTimer = RandRange(30, 60);
            return;
        }

        if (GoTo(c, c->home, ACT_GO_HOME)) {
            return;
        }
    }

    /* work */
    if (c->job >= 0 && c->age >= 16 && c->age < 67 && !sleepTime) {
        float start = 8.0f + (c->id % 3) * 0.5f + (owl ? 2 : 0);
        float limit = HasTrait(c, TRAIT_WORKAHOLIC) ? 600 : 480;

        if (h >= start && h < start + 10 && c->workedToday < limit && c->needs[NEED_ENERGY] > 15) {
            if (BuildingWorks(&G.buildings[c->job]) && GoTo(c, c->job, ACT_WORK)) {
                return;
            }
        }
    }

    /* adopt a pet */
    if (c->pet < 0 && c->money > 260 &&
        (HasTrait(c, TRAIT_ANIMAL_LOVER) ? RandF() < 0.25f : RandF() < 0.02f)) {
        int ps = FindService(c, SERVICE_PETS);

        if (ps >= 0 && GoTo(c, ps, ACT_ADOPT)) {
            return;
        }
    }

    /* most urgent need */
    float weights[NEED_COUNT] = {1.3f, 0.0f, 1.0f, 0.9f, 1.2f, 0.6f, 0.7f};

    if (HasTrait(c, TRAIT_FOODIE)) {
        weights[NEED_HUNGER] += 0.4f;
    }

    if (HasTrait(c, TRAIT_THRILL_SEEKER)) {
        weights[NEED_FUN] += 0.4f;
    }

    if (HasTrait(c, TRAIT_SOCIAL_BUTTERFLY)) {
        weights[NEED_SOCIAL] += 0.5f;
    }

    if (HasTrait(c, TRAIT_SHOPAHOLIC)) {
        weights[NEED_SHOPPING] += 0.6f;
    }

    if (HasTrait(c, TRAIT_NATURE_LOVER)) {
        weights[NEED_COMFORT] += 0.4f;
    }

    int order[NEED_COUNT];
    float score[NEED_COUNT];

    for (int n = 0; n < NEED_COUNT; n++) {
        order[n] = n;
        score[n] = (100 - c->needs[n]) * weights[n] + RandRange(0, 8);
    }

    for (int i = 0; i < NEED_COUNT; i++) {
        for (int k = i + 1; k < NEED_COUNT; k++) {
            if (score[order[k]] > score[order[i]]) {
                int t = order[i];
                order[i] = order[k];
                order[k] = t;
            }
        }
    }

    for (int i = 0; i < 3; i++) {
        NeedType n = (NeedType)order[i];

        if (n == NEED_ENERGY) {
            continue;
        }

        if (score[n] < 25) {
            break;
        }

        int count = 0;
        int v = FindVenue(c, n, &count);

        if (v >= 0 && GoTo(c, v, NeedActivity(n))) {
            return;
        }

        if (score[n] > 40 && RandF() < 0.5f) {
            if (count == 0) {
                CitizenThink(c, NoVenueThought(n), NeedEmote(n));
            } else if (c->money < 20) {
                CitizenThink(c, "I can't afford anything...", EMO_SAD);
            } else {
                CitizenThink(c, "Everything is full or out of reach!", EMO_ANGER);
            }
        }
    }

    /* nothing urgent: stroll, relax at home */
    if (c->needs[NEED_ENERGY] < 35 && c->home >= 0) {
        if (c->state == CS_HOME && c->target == c->home) {
            c->stateTimer = RandRange(30, 90);
            c->act = ACT_SLEEP;
            return;
        }

        if (GoTo(c, c->home, ACT_GO_HOME)) {
            return;
        }
    }

    if (RandF() < 0.55f && !sleepTime) {
        Wander(c);
        return;
    }

    if (c->home >= 0) {
        if (c->state == CS_HOME && c->target == c->home) {
            c->stateTimer = RandRange(30, 90);
            c->act = ACT_NONE;
            return;
        }

        if (GoTo(c, c->home, ACT_GO_HOME)) {
            return;
        }
    }

    c->state = CS_IDLE;
    c->stateTimer = RandRange(15, 40);
}

/* ------------------------------------------------------------------ */
/* Arriving inside buildings                                            */
/* ------------------------------------------------------------------ */
static void MakeFriends(Citizen* c, int b) {
    int ci = CitizenIndex(c);

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* o = &G.citizens[i];

        if (i == ci || !o->alive || o->npc || o->state != CS_INSIDE || o->target != b) {
            continue;
        }

        bool already = false;

        for (int f = 0; f < c->friendCount; f++) {
            if (c->friends[f] == i) {
                already = true;
            }
        }

        if (already) {
            c->needs[NEED_SOCIAL] = fminf(100, c->needs[NEED_SOCIAL] + 12);

            if (RandF() < 0.3f) {
                CitizenThink(c, TextFormat("Bumped into my friend %s!", o->name), EMO_HAPPY);
            }
            /* romance */
            if (c->partner < 0 && o->partner < 0 && c->age >= 18 && o->age >= 18 &&
                c->happiness > 55 && o->happiness > 55 && RandF() < 0.15f) {
                c->partner = i;
                o->partner = ci;
                CitizenThink(c, TextFormat("I think I'm in love with %s!", o->name), EMO_HEARTS);
                CitizenThink(o, TextFormat("%s and me... it's official!", c->name), EMO_HEARTS);
                Notify(TextFormat("%s and %s fell in love!", c->name, o->name), EMO_HEARTS, PINK,
                       -1, ci);
                LogEvent("%s and %s became a couple", c->name, o->name);
            }

            continue;
        }

        float chance = 0.12f;

        if (HasTrait(c, TRAIT_SOCIAL_BUTTERFLY) || HasTrait(o, TRAIT_SOCIAL_BUTTERFLY)) {
            chance += 0.15f;
        }

        if (HasTrait(c, TRAIT_LONER)) {
            chance -= 0.08f;
        }

        if (c->traits[0] == o->traits[0] || c->traits[1] == o->traits[1]) {
            chance += 0.15f;
        }

        if (RandF() < chance && c->friendCount < MAX_FRIENDS && o->friendCount < MAX_FRIENDS) {
            c->friends[c->friendCount++] = i;
            o->friends[o->friendCount++] = ci;
            CitizenThink(c, TextFormat("Made a new friend: %s!", o->name), EMO_HEART);
            CitizenThink(o, TextFormat("%s is really nice!", c->name), EMO_HAPPY);
        }
    }
}

static void Arrive(Citizen* c) {
    int bi = c->target;
    c->pathLen = 0;

    if (c->act == ACT_LEAVE_TOWN) {
        CitizenRemove(CitizenIndex(c), c->npc ? NULL : "left town.");
        return;
    }

    if (bi < 0 || !G.buildings[bi].alive) {
        c->state = CS_IDLE;
        c->stateTimer = RandRange(3, 15);
        return;
    }

    Building* b = &G.buildings[bi];
    const BuildingDef* d = &DEFS[b->def];

    if (c->state == CS_ARRIVING || bi == c->home) {
        c->state = CS_HOME;
        c->stateTimer = RandRange(20, 60);

        if (c->act != ACT_SLEEP && c->act != ACT_GO_HOME) {
            c->act = ACT_NONE;
        }

        if (c->act == ACT_GO_HOME) {
            c->act = ACT_NONE;
        }

        return;
    }

    if (c->act == ACT_WORK) {
        c->state = CS_INSIDE;
        c->stateTimer = HasTrait(c, TRAIT_WORKAHOLIC) ? 300 : 240;
        b->workers++;
        b->visitors++;
        return;
    }

    if (b->visitors >= d->capacity && d->capacity > 0) {
        CitizenThink(c, "It's full! What a waste of time.", EMO_ANGRY);
        c->state = CS_IDLE;
        c->stateTimer = 5;
        return;
    }

    float price = c->npc == 2 ? PriceOf(d) * 2 : PriceOf(d);

    if (c->npc == 1) {
        /* raider: robs the shop unless police are around */
        Tile* t = TileAt(b->entX, b->entZ);

        bool police = t && t->coverage[SERVICE_POLICE] > 0.2f;
        bool watched = !police && PolicyOn(POLICY_WATCH) && RandF() < 0.5f;

        if (police || watched) {
            Notify(TextFormat(watched ? "Neighbours spotted a raider at %s and called it in!"
                                      : "Police caught a raider at %s!",
                              b->name),
                   EMO_STAR, SKYBLUE, bi, -1);
            CitizenThink(c, "Busted!", EMO_ANGER);
        } else {
            float loss = fminf(G.eco.money * 0.03f + 50, 600);
            G.eco.money -= loss;
            G.eco.expensesToday += loss;
            b->rating = fmaxf(0, b->rating - 15);
            Notify(TextFormat("A raider robbed %s! (-%s)", b->name, FmtMoney(loss)), EMO_ALERT,
                   ORANGE, bi, -1);
            LogEvent("Raider stole %s from %s", FmtMoney(loss), b->name);
            FxText(BuildingCenter(b), TextFormat("-%s", FmtMoney(loss)), RED);
        }

        c->visits = 99;
        c->state = CS_IDLE;
        c->stateTimer = 1;
        return;
    }

    if (price > c->money) {
        CitizenThink(c, "Too expensive for me...", EMO_SAD);
        c->state = CS_IDLE;
        c->stateTimer = 5;
        return;
    }

    if (price > 0) {
        c->money -= price;
        Earn(price, BuildingCenter(b), true);
        b->revenueToday += price;
        b->revenueTotal += price;

        if (G.eco.priceLevel > 1.4f && RandF() < 0.4f) {
            CitizenThink(c, "Prices here are a rip-off!", EMO_ANGER);
        }
    }

    b->visitors++;
    b->visitsToday++;
    b->visitsTotal++;
    c->visits++;
    c->state = CS_INSIDE;
    c->stateTimer = d->visitMinutes * RandRange(0.8f, 1.2f);

    if (c->act == ACT_CLINIC) {
        c->stateTimer = 120;
    }

    if (c->act == ACT_ADOPT && c->pet < 0) {
        c->pet = PetSpawn(CitizenIndex(c), c->home, BuildingDoor(b));

        if (c->pet >= 0) {
            CitizenThink(c, "I adopted a pet! Best day ever!", EMO_HEARTS);

            if (RandF() < 0.25f) {
                Notify(TextFormat("%s adopted a pet!", c->name), EMO_HEART, PINK, -1,
                       CitizenIndex(c));
            }

            LogEvent("%s adopted a pet", c->name);
        }
    }

    if (c->npc == 0) {
        MakeFriends(c, bi);
    }
}

/* A line that fits the place: nobody says "Wheee!" about the toilets. */
static const char* GreatVisitThought(const BuildingDef* d) {
    static const char* thrill[] = {"Wheee! What a rush!", "My stomach is still up there!",
                                   "AGAIN! AGAIN!"};
    static const char* spooky[] = {"I screamed so loud!", "Spooky! I loved it!",
                                   "My heart's still racing!"};
    static const char* geek[] = {"Mind = blown.", "I learned so much!", "Nerd heaven!"};
    static const char* animal[] = {"The animals were adorable!", "I made a furry friend!",
                                   "So cute!"};
    static const char* sport[] = {"What a workout!", "I feel so alive!", "New personal best!"};
    static const char* nature[] = {"So peaceful here.", "Fresh air does wonders.",
                                   "I could stay here all day."};
    static const char* food[] = {"Delicious!", "Best meal in ages!", "My compliments to the chef!"};
    static const char* shop[] = {"Love my new stuff!", "What a bargain!", "Retail therapy works!"};
    static const char* clean[] = {"Squeaky clean!", "So fresh!", "Ahh, much better."};
    static const char* social[] = {"Great company tonight!", "What a fun crowd!",
                                   "I love this place!"};
    static const char* other[] = {"That was AMAZING!", "Best time ever!",
                                  "Can't wait to come back!"};
    const char* const* set = other;
    unsigned t = d->tags;
    float best = 0;
    int top = -1; /* the need this place is mostly for */

    for (int n = 0; n < NEED_COUNT; n++) {
        if (d->gain[n] > best) {
            best = d->gain[n];
            top = n;
        }
    }

    if (t & TAG_THRILL) {
        set = thrill;
    } else if (t & TAG_SPOOKY) {
        set = spooky;
    } else if (t & TAG_GEEK) {
        set = geek;
    } else if (t & TAG_ANIMAL) {
        set = animal;
    } else if (t & TAG_SPORT) {
        set = sport;
    } else if (top == NEED_HUNGER || (t & TAG_FOOD)) {
        set = food;
    } else if (top == NEED_SHOPPING || (t & TAG_SHOP)) {
        set = shop;
    } else if (top == NEED_HYGIENE) {
        set = clean;
    } else if (t & TAG_NATURE) {
        set = nature;
    } else if (top == NEED_SOCIAL || (t & TAG_SOCIAL)) {
        set = social;
    }

    return set[RandInt(0, 2)];
}

static void LeaveVenue(Citizen* c) {
    Building* b = c->target >= 0 ? &G.buildings[c->target] : NULL;

    if (b && b->alive) {
        const BuildingDef* d = &DEFS[b->def];

        if (b->visitors > 0) {
            b->visitors--;
        }

        if (c->act == ACT_WORK) {
            if (b->workers > 0) {
                b->workers--;
            }
        } else if (c->act == ACT_CLINIC) {
            c->sickness = 0;
            c->sickDays = 0;
            CitizenThink(c, "The doctor fixed me right up!", EMO_HAPPY);
        } else {
            /* satisfaction */
            int staff = JobCount(c->target);
            float quality =
                d->jobs > 0 ? 0.55f + 0.45f * fminf(1.0f, staff / (float)d->jobs) : 1.0f;
            float aff = TraitAffinity(c, d);
            float novelty = Novelty(c, d);
            int repeats = VarietyMatters(d) ? RecentCount(c, b->def) : 0;

            for (int n = 0; n < NEED_COUNT; n++) {
                c->needs[n] = fminf(100, c->needs[n] + d->gain[n] * quality * fminf(1.4f, aff) *
                                                           NoveltyFor((NeedType)n, novelty));
            }

            RememberVisit(c, d);

            /* the building's rating is about the place itself, not the visitor's boredom */
            float sat = quality * aff * 55 + RandRange(-10, 25) - (G.eco.priceLevel - 1) * 30;
            b->rating = Lerp(b->rating, Clamp01(sat / 100.0f) * 100, 0.15f);
            sat *= 0.55f + 0.45f * novelty;

            if (repeats >= 2 && RandF() < 0.5f) {
                static const char* bored[] = {"%s again? Same old, same old.",
                                              "Not %s again... we need something new!",
                                              "%s... every single day."};
                CitizenThink(c, TextFormat(bored[RandInt(0, 2)], d->name), EMO_DOTS);
            } else if (sat > 75) {
                CitizenThink(c, TextFormat("%s (%s)", GreatVisitThought(d), b->name),
                             d->tags & TAG_THRILL ? EMO_STARS : EMO_HAPPY);
                c->moodBonus = 8;
                c->moodBonusTimer = 240;
                FxSpawn(FX_HEART, Vector3Add(BuildingDoor(b), (Vector3){0, 0.5f, 0}),
                        (Vector3){0, 0.6f, 0}, 1.5f, 0.25f, PINK);
            } else if (sat < 25) {
                CitizenThink(c, TextFormat("%s was disappointing.", b->name), EMO_SAD);
            } else if (d->tags & TAG_FOOD) {
                CitizenThink(c, "Yum!", EMO_HAPPY);
            } else if (d->gain[NEED_HYGIENE] > 0) {
                CitizenThink(c, "Much better.", EMO_NONE);
            }
            /* litter: people drop trash after eating if no bins nearby */
            if ((d->tags & TAG_FOOD) && RandF() < (PolicyOn(POLICY_SWEEPERS) ? 0.15f : 0.35f)) {
                Tile* t = TileAt(b->entX, b->entZ);
                bool bin = false;

                for (int x = b->entX - 3; x <= b->entX + 3 && !bin; x++) {
                    for (int z = b->entZ - 3; z <= b->entZ + 3 && !bin; z++) {
                        int bb = BuildingAt(x, z);

                        if (bb >= 0 && strcmp(DEFS[G.buildings[bb].def].id, "trash") == 0) {
                            bin = true;
                        }
                    }
                }

                if (t && !bin) {
                    t->litter = fminf(3, t->litter + 0.5f);
                }
            }
        }

        c->pos = BuildingDoor(b);
    }

    c->state = CS_IDLE;
    c->stateTimer = 0;
    Decide(c);
}

/* ------------------------------------------------------------------ */
/* Movement                                                             */
/* ------------------------------------------------------------------ */
static Vector3 WaypointFor(const Citizen* c, int i) {
    int code = c->path[i];
    int x = code % MAP_W, z = code / MAP_W;
    Vector3 p = TileCenter(x, z);

    /* direction of travel at this waypoint */
    int j = i + 1 < c->pathLen ? i + 1 : i;
    int k = i > 0 ? i - 1 : i;
    int nx = c->path[j] % MAP_W, nz = c->path[j] / MAP_W;
    int px = c->path[k] % MAP_W, pz = c->path[k] / MAP_W;
    float dx = (float)(nx - px), dz = (float)(nz - pz);
    float len = sqrtf(dx * dx + dz * dz);

    if (len > 0.01f) {
        dx /= len;
        dz /= len;
        float off = G.tiles[x][z].way == WAY_ROAD ? c->lane : c->lane * 0.35f;

        /* right-hand side of travel direction */
        p.x += -dz * off;
        p.z += dx * off;
    }

    return p;
}

static void Move(Citizen* c, float dt) {
    float spd = 0.9f * c->speed * (c->wheelchair ? 0.8f : 1.0f) * (c->age < 16 ? 1.15f : 1.0f) *
                (c->age > 70 ? 0.75f : 1.0f);
    if (c->act == ACT_LEAVE_TOWN && c->npc == 1) {
        spd *= 1.6f;
    }

    float step = spd * dt;

    while (step > 0 && c->pathPos <= c->pathLen) {
        Vector3 goal;

        if (c->pathPos < c->pathLen) {
            goal = WaypointFor(c, c->pathPos);
        } else if (c->target >= 0 && G.buildings[c->target].alive) {
            goal = BuildingDoor(&G.buildings[c->target]);
        } else {
            goal = c->pos;
        }

        Vector3 d = Vector3Subtract(goal, c->pos);
        d.y = 0;
        float dist = Vector3Length(d);

        if (dist > 0.001f) {
            float desired = atan2f(d.x, d.z) * RAD2DEG;
            c->yaw = AngleLerp(c->yaw, desired, Clamp01(dt * 10));
        }

        if (dist <= step) {
            c->pos.x = goal.x;
            c->pos.z = goal.z;
            step -= dist;
            c->pathPos++;

            if (c->pathPos > c->pathLen) {
                Arrive(c);
                return;
            }
        } else {
            c->pos = Vector3Add(c->pos, Vector3Scale(d, step / dist));
            step = 0;
        }
    }

    if (c->pathPos > c->pathLen) {
        Arrive(c);
    }
}

/* ------------------------------------------------------------------ */
/* Needs & feelings                                                     */
/* ------------------------------------------------------------------ */
static void UpdateNeeds(Citizen* c, float dtMin) {
    float hr = dtMin / 60.0f;
    float rate[NEED_COUNT] = {4.5f, 3.2f, 3.6f, 3.0f, 2.8f, 1.3f, 0.0f};

    if (HasTrait(c, TRAIT_FOODIE)) {
        rate[NEED_HUNGER] *= 1.4f;
    }

    if (HasTrait(c, TRAIT_LAZY)) {
        rate[NEED_ENERGY] *= 1.3f;
    }

    if (HasTrait(c, TRAIT_THRILL_SEEKER)) {
        rate[NEED_FUN] *= 1.4f;
    }

    if (HasTrait(c, TRAIT_SOCIAL_BUTTERFLY)) {
        rate[NEED_SOCIAL] *= 1.5f;
    }

    if (HasTrait(c, TRAIT_LONER)) {
        rate[NEED_SOCIAL] *= 0.5f;
    }

    if (HasTrait(c, TRAIT_SHOPAHOLIC)) {
        rate[NEED_SHOPPING] *= 1.8f;
    }

    if (c->age < 16) {
        rate[NEED_FUN] *= 1.4f;
        rate[NEED_SHOPPING] *= 0.3f;
    }

    bool atHome = c->state == CS_HOME;
    bool sleeping = atHome && c->act == ACT_SLEEP;

    for (int n = 0; n < NEED_COUNT; n++) {
        c->needs[n] -= rate[n] * hr;
    }

    if (atHome) {
        c->needs[NEED_ENERGY] += (sleeping ? 14.0f : 5.0f) * hr;
        Tile* t = c->home >= 0 && G.buildings[c->home].entX >= 0
                      ? TileAt(G.buildings[c->home].entX, G.buildings[c->home].entZ)
                      : NULL;
        float water = t ? t->coverage[SERVICE_WATER] : 0;

        /* home covers the basics only: a town without food, toilets and fun
         * feels it (a water tower makes home showers much better) */
        c->needs[NEED_HYGIENE] += (1.6f + 5.0f * water) * hr;

        if (c->needs[NEED_HUNGER] < 40 && c->money > 2) {
            c->needs[NEED_HUNGER] += 6.0f * hr;
            c->money -= 2.5f * hr;
        }

        c->needs[NEED_SOCIAL] += (c->partner >= 0 ? 4.0f : 0.6f) * hr;

        if (c->pet >= 0) {
            c->needs[NEED_SOCIAL] += 1.5f * hr;
            c->needs[NEED_FUN] += 1.0f * hr;
        }

        c->needs[NEED_FUN] += 1.0f * hr;
    }

    if (c->state == CS_INSIDE && c->act == ACT_WORK) {
        c->needs[NEED_ENERGY] -= 1.5f * hr;
        c->needs[NEED_SOCIAL] += 1.5f * hr;

        if (HasTrait(c, TRAIT_WORKAHOLIC)) {
            c->needs[NEED_FUN] += 3.0f * hr;
        }
    }

    if (c->state == CS_WALKING && c->pet >= 0) {
        c->needs[NEED_FUN] += 0.5f * hr;
    }

    if (c->state == CS_WALKING && c->act == ACT_STROLL) {
        c->needs[NEED_FUN] += 2.0f * hr;
        c->needs[NEED_SOCIAL] += 1.0f * hr;
    }

    /* comfort tracks the local environment */
    int x = (int)floorf(c->pos.x), z = (int)floorf(c->pos.z);

    if (c->state == CS_HOME && c->home >= 0) {
        x = G.buildings[c->home].x;
        z = G.buildings[c->home].z;
    }

    Tile* t = TileAt(x, z);

    if (t) {
        float env =
            55 + t->beauty * 6 -
            t->pollution * (HasTrait(c, TRAIT_NATURE_LOVER) || HasTrait(c, TRAIT_NEAT) ? 14 : 8) -
            t->litter * (HasTrait(c, TRAIT_NEAT) ? 10 : 4);
        if (HasTrait(c, TRAIT_NATURE_LOVER)) {
            env += t->beauty * 3;
        }

        env += t->coverage[SERVICE_POLICE] * 6 + t->coverage[SERVICE_FIRE] * 4 +
               t->coverage[SERVICE_HEALTH] * 4;

        /* a crowded home is hard to relax in */
        bool cramped = c->state == CS_HOME && HomeCrowded(c->home);

        if (cramped) {
            /* one extra person hurts a small house more than a big tower */
            env -= 40.0f * (float)HomeOverflow(c->home) /
                   (float)DEFS[G.buildings[c->home].def].capacity;
        }

        c->needs[NEED_COMFORT] = Lerp(c->needs[NEED_COMFORT], fminf(100, env), Clamp01(hr * 0.6f));

        if (t->pollution > 2.0f && RandF() < 0.002f * dtMin) {
            CitizenThink(c, "Ugh, the air here stinks!", EMO_CLOUD);
        }

        if (cramped && RandF() < 0.002f * dtMin) {
            CitizenThink(c, "It's so cramped at home...", EMO_SWIRL);
        }

        if (t->beauty > 6.0f && RandF() < 0.0015f * dtMin) {
            CitizenThink(c, "What a lovely neighbourhood.", EMO_HAPPY);
        }

        if (t->litter > 1.5f && RandF() < 0.002f * dtMin) {
            CitizenThink(c, "So much litter around here...", EMO_ANGER);
        }
    }

    for (int n = 0; n < NEED_COUNT; n++) {
        c->needs[n] = Clamp(c->needs[n], 0, 100);
    }

    /* happiness */
    float w[NEED_COUNT] = {1.3f, 1.0f, 1.0f, 0.8f, 0.9f, 0.35f, 0.9f};
    float sum = 0, ws = 0;

    for (int n = 0; n < NEED_COUNT; n++) {
        sum += c->needs[n] * w[n];
        ws += w[n];
    }

    float target = 18 + 0.82f * sum / ws;

    if (c->home < 0) {
        target -= 25;
    }

    if (c->job < 0 && c->age >= 18 && c->age < 67) {
        target -= HasTrait(c, TRAIT_WORKAHOLIC) ? 12 : 5;
    }

    if (c->money < 30) {
        target -= 10;
    }

    if (c->partner >= 0) {
        target += 6;
    }

    if (c->pet >= 0) {
        target += HasTrait(c, TRAIT_ANIMAL_LOVER) ? 10 : 4;
    }

    target += c->friendCount * 1.5f;
    target -= G.eco.taxRate * 60 * (HasTrait(c, TRAIT_FRUGAL) ? 1.5f : 1.0f) - 3;

    if (c->sickness > 0) {
        target -= 15;
    }

    if (G.eco.money < 0 && c->npc == 0) {
        target -= 12; /* broke town: services cut, nobody feels safe */
    }

    if (c->grief > 0) {
        target -= 18;
        c->grief -= MinutesElapsed(dtMin);
    }

    if (c->moodBonusTimer > 0) {
        target += c->moodBonus;
        c->moodBonusTimer -= MinutesElapsed(dtMin);
    }

    if (G.season == SEASON_WINTER && t && t->beauty > 3) {
        target += 3;
    }

    if (PolicyOn(POLICY_FESTIVALS)) {
        target += 5;
    }

    c->happiness = Lerp(c->happiness, Clamp(target, 0, 100), Clamp01(hr * 0.8f));

    /* complaining */
    if (RandF() < 0.0015f * dtMin) {
        if (c->needs[NEED_HUNGER] < 15) {
            CitizenThink(c, "So... hungry...", EMO_EXCLAIM);
        } else if (c->needs[NEED_ENERGY] < 15) {
            CitizenThink(c, "I can barely keep my eyes open.", EMO_SLEEP);
        } else if (c->needs[NEED_HYGIENE] < 15) {
            CitizenThink(c, "I need a shower. Badly.", EMO_DROP);
        } else if (c->needs[NEED_FUN] < 15) {
            CitizenThink(c, "Boooored.", EMO_DOTS);
        } else if (c->happiness > 85) {
            CitizenThink(c, "Life in this town is great!", EMO_HEART);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Life events                                                          */
/* ------------------------------------------------------------------ */
static void Die(Citizen* c) {
    int ci = CitizenIndex(c);
    int cem = -1;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (b->alive && DEFS[b->def].kind == KIND_CEMETERY &&
            b->residents < DEFS[b->def].capacity) {
            cem = i;
            break;
        }
    }

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* o = &G.citizens[i];

        if (!o->alive || i == ci) {
            continue;
        }

        bool close = o->partner == ci;

        for (int f = 0; f < o->friendCount; f++) {
            if (o->friends[f] == ci) {
                close = true;
            }
        }

        if (close) {
            o->grief = cem >= 0 ? 600 : 1800;
            CitizenThink(o, TextFormat("I miss %s so much...", c->name), EMO_HEART_BROKEN);
        }
    }

    if (cem >= 0) {
        G.buildings[cem].residents++;
        Notify(TextFormat("%s passed away aged %d. Laid to rest in the cemetery.", c->name,
                          (int)c->age),
               EMO_HEART_BROKEN, GRAY, cem, -1);
    } else {
        Notify(TextFormat("%s passed away aged %d. There is no cemetery!", c->name, (int)c->age),
               EMO_HEART_BROKEN, GRAY, -1, -1);
    }

    G.eco.deaths++;
    CitizenRemove(ci, TextFormat("passed away aged %d.", (int)c->age));
}

void CitizensHourly(void) {
    HousingHourly((int)(G.eco.minuteOfDay / 60));

    /* job market */
    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive || c->npc || c->job >= 0 || c->age < 16 || c->age >= 67 || c->home < 0) {
            continue;
        }

        Building* h = &G.buildings[c->home];
        int best = -1;
        float bd = 1e9f;

        for (int b = 0; b < G.buildingCount; b++) {
            Building* w = &G.buildings[b];

            if (!BuildingWorks(w) || DEFS[w->def].jobs <= 0) {
                continue;
            }

            if (JobCount(b) >= DEFS[w->def].jobs) {
                continue;
            }

            float d = fabsf((float)(w->entX - h->entX)) + fabsf((float)(w->entZ - h->entZ));

            if (DEFS[w->def].tags & TAG_GEEK && HasTrait(c, TRAIT_GEEK)) {
                d -= 10;
            }

            if (d < bd) {
                bd = d;
                best = b;
            }
        }

        if (best >= 0) {
            c->job = best;
            CitizenThink(c, TextFormat("I got a job at %s!", G.buildings[best].name), EMO_STAR);
        }
    }
}

static void Daily(Citizen* c) {
    int ci = CitizenIndex(c);
    c->age += 0.5f;
    c->workedToday = 0;

    if (c->npc) {
        return;
    }
    /* growing up */
    if (c->age >= 16 && c->age < 16.5f) {
        CitizenThink(c, "I'm all grown up now!", EMO_STAR);
    }
    /* old age */
    if (c->age > 78 && RandF() < (c->age - 76) * 0.04f) {
        Die(c);
        return;
    }
    /* illness */
    Tile* t = c->home >= 0 ? TileAt(G.buildings[c->home].x, G.buildings[c->home].z) : NULL;
    float risk = 0.015f + (t ? t->pollution * 0.02f : 0) + (c->age > 65 ? 0.03f : 0);

    if (c->sickness <= 0 && RandF() < risk) {
        c->sickness = 1;
        c->sickDays = 0;
        CitizenThink(c, "I don't feel so good...", EMO_SWIRL);
    } else if (c->sickness > 0) {
        c->sickDays += 1;

        if (c->sickDays > 3 && RandF() < 0.25f && c->age > 50) {
            Die(c);
            return;
        }

        if (c->sickDays > 2 && RandF() < 0.5f) {
            c->sickness = 0;
            CitizenThink(c, "Finally feeling better.", EMO_HAPPY);
        }
    }
    /* babies */
    if (c->partner >= 0 && c->partner > ci && c->age < 45 && G.citizens[c->partner].age < 45 &&
        c->home >= 0 && RandF() < 0.10f) {
        Building* h = &G.buildings[c->home];

        /* a family may grow past its home's capacity: the home gets crowded,
         * and single adults there will look for a place of their own */
        int n = ResidentCount(c->home), cap = DEFS[h->def].capacity;

        if (n < cap + HOME_CROWD_EXTRA && (n < cap || RandF() < 0.5f)) {
            int k = CitizenSpawn(c->home, false);

            if (k >= 0) {
                Citizen* kid = &G.citizens[k];
                kid->age = 0;
                const char* ln = strchr(c->name, ' ');
                char first[16];
                snprintf(first, sizeof first, "%s", s_first[RandInt(0, 49)]);
                snprintf(kid->name, sizeof(kid->name), "%s%s", first, ln ? ln : "");
                snprintf(kid->flag, sizeof(kid->flag), "%s", G.eco.flag);
                kid->money = 20;
                G.eco.births++;
                Notify(TextFormat("A baby was born: welcome %s!", kid->name), EMO_HEARTS, PINK, -1,
                       k);
                CitizenThink(c, "We're parents!", EMO_HEARTS);
                CitizenThink(&G.citizens[c->partner], "Our little one is here!", EMO_HEARTS);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Update                                                               */
/* ------------------------------------------------------------------ */
static int s_lastDay = -1;
static int s_lastHour = -1;

/* Forget the last simulated day/hour so a new or loaded town doesn't run an extra
 * daily/hourly tick (ageing, illness, births) on its first frame. */
void CitizensResetClock(void) {
    s_lastDay = -1;
    s_lastHour = -1;
    memset(s_recent, 0, sizeof(s_recent));
}

void CitizensUpdate(float dtMin, float dt) {
    EnsureModels();
    float simDt =
        dt * (G.eco.speed == 0 ? 0 : (G.eco.speed == 1 ? 1.0f : (G.eco.speed == 2 ? 2.0f : 4.0f)));
    bool newDay = G.eco.dayIndex != s_lastDay;
    int hour = (int)(G.eco.minuteOfDay / 60);
    bool newHour = hour != s_lastHour;

    if (s_lastDay < 0) {
        newDay = false;
    }

    s_lastDay = G.eco.dayIndex;
    s_lastHour = hour;

    if (newHour) {
        CitizensHourly();
    }

    int pop = 0;
    float happy = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive) {
            continue;
        }

        if (newDay) {
            Daily(c);

            if (!c->alive) {
                continue;
            }
        }

        if (c->emoteTimer > 0) {
            c->emoteTimer -= dt;
        }

        if (c->thoughtTimer > 0) {
            c->thoughtTimer -= dtMin;
        }

        c->animTime += simDt;

        if (dtMin <= 0) {
            if (c->npc == 0) {
                pop++;
                happy += c->happiness;
            }

            continue;
        }

        if (c->npc == 0) {
            UpdateNeeds(c, dtMin);
            pop++;
            happy += c->happiness;

            /* moving out if miserable */
            if (c->happiness < 30) {
                c->unhappyMinutes += dtMin;
            } else {
                c->unhappyMinutes = fmaxf(0, c->unhappyMinutes - dtMin * 0.5f);
            }

            if (c->unhappyMinutes > 1440 && c->act != ACT_LEAVE_TOWN && c->state != CS_WALKING) {
                /* name the worst need so the player knows what to fix */
                int worst = 0;

                for (int n = 1; n < NEED_COUNT; n++) {
                    if (n != NEED_ENERGY && c->needs[n] < c->needs[worst]) {
                        worst = n;
                    }
                }

                const char* why = c->home < 0 ? "no home"
                                  : G.eco.money < 0
                                      ? "the town is broke"
                                      : TextFormat("not enough %s", NeedName((NeedType)worst));
                Notify(TextFormat("%s is moving out (%s).", c->name, why), EMO_SAD, ORANGE, -1, i);
                LogEvent("%s moved out (%s)", c->name, why);
                G.eco.departures++;
                int ex, ez;
                int cx, cz;
                TileOf(c, &cx, &cz);
                ExitBuilding(c);
                c->act = ACT_LEAVE_TOWN;
                c->home = -1;
                c->job = -1;

                if (RoadEdgeTile(&ex, &ez)) {
                    int len = FindPath(cx, cz, ex, ez, c->path, MAX_PATH, false);

                    if (len > 0) {
                        c->pathLen = len;
                        c->pathPos = 0;
                        c->state = CS_WALKING;
                        c->target = -1;
                        CitizenThink(c, "Goodbye, town.", EMO_SAD);
                        continue;
                    }
                }

                CitizenRemove(i, "moved away.");
                continue;
            }
        }

        switch (c->state) {
            case CS_WALKING:
            case CS_ARRIVING:
                Move(c, simDt);
                break;
            case CS_HOME:
            case CS_INSIDE:
                c->stateTimer -= dtMin;

                if (c->act == ACT_WORK && c->state == CS_INSIDE && c->job >= 0) {
                    c->workedToday += dtMin;
                    const BuildingDef* jd = &DEFS[G.buildings[c->job].def];
                    float wage = 10.0f * dtMin / 60.0f;
                    c->money += wage * (1 - G.eco.taxRate);
                    G.eco.money += wage * G.eco.taxRate;
                    G.eco.incomeToday += wage * G.eco.taxRate;

                    if (jd->kind == KIND_WORK && jd->income > 0) {
                        float inc = jd->income * dtMin / 60.0f *
                                    (PolicyOn(POLICY_CLEAN_AIR) ? 0.75f : 1.0f);
                        G.buildings[c->job].revenueToday += inc;
                        Earn(inc, BuildingCenter(&G.buildings[c->job]), false);
                    }
                }

                if (c->state == CS_HOME && c->act == ACT_SLEEP) {
                    c->emote = EMO_SLEEP;
                    c->emoteTimer = 0.5f;
                }

                if (c->stateTimer <= 0) {
                    if (c->state == CS_INSIDE) {
                        LeaveVenue(c);
                    } else {
                        Decide(c);
                    }
                }
                break;
            case CS_IDLE:
            case CS_WANDER:
                c->stateTimer -= dtMin;

                if (c->stateTimer <= 0) {
                    Decide(c);
                }
                break;
            default:
                break;
        }
    }

    G.eco.population = pop;
    G.eco.avgHappiness = pop > 0 ? happy / pop : 0;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                              */
/* ------------------------------------------------------------------ */
void CitizenDrawAll(bool shadowPass) {
    EnsureModels();

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive) {
            continue;
        }

        if (c->state == CS_HOME || c->state == CS_INSIDE) {
            continue;
        }

        if (!RenderSphereVisible(Vector3Add(c->pos, (Vector3){0, 0.2f, 0}), 0.35f)) {
            continue;
        }

        ModelEntry* e = ModelGet(s_modelIds[c->model]);

        if (!e) {
            continue;
        }

        bool moving = c->state == CS_WALKING || c->state == CS_ARRIVING;
        int slot = moving ? (c->wheelchair
                                 ? AS_WC_MOVE
                                 : (c->act == ACT_LEAVE_TOWN && c->npc == 1 ? AS_SPRINT : AS_WALK))
                          : (c->wheelchair ? AS_WC_SIT : AS_IDLE);
        int ai = s_animIdx[c->model][slot];
        float scale = c->age < 16 ? 0.30f : 0.42f;

        if (c->age < 16) {
            scale = 0.26f + c->age / 16.0f * 0.12f;
        }

        Vector3 pos = c->pos;

        if (c->wheelchair) {
            DrawModelLit(s_wheelchairModel, pos, c->yaw, scale, WHITE);
            pos.y += 0.0f;
        }

        if (e->anims && ai >= 0 && ai < e->animCount) {
            ModelAnimation* a = &e->anims[ai];
            int frame = (int)(c->animTime * 30.0f * (moving ? c->speed * 1.1f : 1.0f)) %
                        (a->frameCount > 0 ? a->frameCount : 1);
            UpdateModelAnimationBones(e->model, *a, frame);
        }

        Color tint = WHITE;

        if (G.ui.selectedCitizen == i && !shadowPass) {
            SetEmissive((Vector3){0.25f, 0.22f, 0.05f});
        }

        DrawModelLit(s_modelIds[c->model], pos, c->yaw, scale, tint);

        if (G.ui.selectedCitizen == i && !shadowPass) {
            SetEmissive((Vector3){0, 0, 0});
        }
        /* accessories follow the head bone */
        int acc = -1;

        if (G.season == SEASON_SUMMER && !IsNight() && (c->id % 3 == 0)) {
            acc = s_sunglassesModel;
        } else if (c->glasses) {
            acc = s_glassesModel;
        }

        if (acc >= 0 && e->model.meshCount > 0 && e->model.meshes[0].boneMatrices &&
            e->model.boneCount > 6 && !shadowPass) {
            Matrix inst = MatrixMultiply(
                MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(c->yaw * DEG2RAD)),
                MatrixTranslate(pos.x, pos.y, pos.z));
            Matrix head = e->model.meshes[0].boneMatrices[6];
            DrawModelLitMatrix(acc, MatrixMultiply(head, inst), WHITE);
        }

        if (c->age > 72 && !c->wheelchair && !shadowPass) {
            Vector3 side = {cosf(c->yaw * DEG2RAD) * -0.12f, 0, -sinf(c->yaw * DEG2RAD) * -0.12f};
            DrawModelLit(s_caneModel, Vector3Add(pos, side), c->yaw, scale, WHITE);
        }

        if (c->state == CS_ARRIVING && !shadowPass) {
            Vector3 side = {cosf(c->yaw * DEG2RAD) * 0.16f, 0, -sinf(c->yaw * DEG2RAD) * 0.16f};
            DrawModelLit(s_luggageModel, Vector3Add(pos, side), c->yaw, scale, WHITE);
        }
    }
}
