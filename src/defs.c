/*
 * Building catalog. Every gameplay building is assembled here from the
 * Kenney packs; composite attractions are built piece by piece.
 * Local coordinates: footprint centred on origin, front (entrance) is +Z.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

#define MAX_DEFS 2400
BuildingDef DEFS[MAX_DEFS];
int DEF_COUNT = 0;

static BuildingDef* D;

static const char* Dup(const char* s) {
    return s ? strdup(s) : NULL;
}

static BuildingDef* NewDef(const char* id, const char* name, BuildCategory cat, BuildingKind kind,
                           int w, int h, int cost, int upkeep) {
    D = &DEFS[DEF_COUNT++];
    memset(D, 0, sizeof(*D));
    D->id = id;
    D->name = name;
    D->cat = cat;
    D->kind = kind;
    D->w = w;
    D->h = h;
    D->cost = cost;
    D->upkeep = upkeep;
    D->scale = 1.0f;
    D->visitMinutes = 60;
    D->radius = 4;
    D->lightColor = (Color){255, 200, 120, 255};
    return D;
}

static void Desc(const char* d) {
    D->desc = d;
}

static void Prev(const char* p) {
    D->preview = p;
}

static void Var(const char* m) {
    if (D->variantCount < MAX_VARIANTS) {
        D->variants[D->variantCount++] = Dup(m);
    }
}

static Part* PA(const char* model, float x, float y, float z, float rot, float s, PartAnim a,
                float speed) {
    if (D->partCount >= MAX_PARTS) {
        TraceLog(LOG_WARNING, "DEFS: too many parts in %s", D->id);
        return &D->parts[MAX_PARTS - 1];
    }

    Part* p = &D->parts[D->partCount++];
    p->model = Dup(model);
    p->x = x;
    p->y = y;
    p->z = z;
    p->rot = rot;
    p->scale = s;
    p->anim = a;
    p->animSpeed = speed;
    p->phase = (float)D->partCount * 0.37f;
    return p;
}

static void P(const char* model, float x, float y, float z, float rot, float s) {
    PA(model, x, y, z, rot, s, ANIM_NONE, 0);
}

/* Tile a w x h area with a floor model of given native size. */
static void Floor(const char* model, float w, float h, float piece, float s, float y) {
    int nx = (int)(w / piece + 0.5f), nz = (int)(h / piece + 0.5f);

    for (int i = 0; i < nx; i++) {
        for (int k = 0; k < nz; k++) {
            P(model, -w / 2 + piece * (i + 0.5f), y, -h / 2 + piece * (k + 0.5f), 0, s);
        }
    }
}

static void RidePt(float x, float y, float z) {
    if (D->ridePathCount < MAX_RIDE_PTS) {
        D->ridePath[D->ridePathCount++] = (Vector3){x, y, z};
    }
}

/* Arc helper: centre (cx,cz), radius r, from angle a0 to a1 (radians, 0 = +X,
 * CCW toward -Z is negative) */
static void RideArc(float cx, float cz, float r, float a0, float a1, float y, int steps) {
    for (int i = 0; i < steps; i++) {
        float t = a0 + (a1 - a0) * (float)i / (float)steps;
        RidePt(cx + cosf(t) * r, y, cz + sinf(t) * r);
    }
}

static void FinishRide(void) {
    float len = 0;

    for (int i = 0; i < D->ridePathCount; i++) {
        len += Vector3Distance(D->ridePath[i], D->ridePath[(i + 1) % D->ridePathCount]);
    }

    D->rideLength = len;
}

#define GAIN(...)                                                      \
    do {                                                               \
        float g_[NEED_COUNT] = {0};                                    \
        struct {                                                       \
            int n;                                                     \
            float v;                                                   \
        } kv_[] = {__VA_ARGS__};                                       \
        for (size_t i_ = 0; i_ < sizeof(kv_) / sizeof(kv_[0]); i_++) { \
            g_[kv_[i_].n] = kv_[i_].v;                                 \
        }                                                              \
        memcpy(D->gain, g_, sizeof(g_));                               \
    } while (0)

/* ------------------------------------------------------------------ */
/* Composite builders                                                   */
/* ------------------------------------------------------------------ */

/* Coaster: two semicircles joined by straights; one straight has a hill.
 * Native pieces start at origin heading +Z; corner-small turns toward -X with
 * radius 2. */
static void Coaster(const char* style, const char* train, const char* car, float trainYaw) {
    const float s = 0.40f;
    const float ox = -0.55f, oz = -0.05f; /* local offset of the native loop centre */
    const float base = 1.0f * s;          /* lift so the track bottom (y=-1) touches ground */
#define NX(v) (((v) + 2.0f) * s + ox)
#define NZ(v) (((v) - 2.0f) * s + oz)
    char m[96];
    const float up = 1.0f * s; /* one track level */
    /* up-ramp on the east straight, down-ramp on the west straight */
    snprintf(m, sizeof m, "coaster/coaster-%s-straight-hill-complete", style);
    P(m, NX(0), base, NZ(0), 0, s);
    P(m, NX(-4), base, NZ(0), 0, s);
    snprintf(m, sizeof m, "coaster/coaster-%s-corner-small", style);
    P(m, NX(0), base + up, NZ(4), 0, s); /* elevated far turn */
    P(m, NX(-2), base + up, NZ(6), 270, s);
    P(m, NX(-4), base, NZ(0), 180, s); /* ground-level near turn */
    P(m, NX(-2), base, NZ(-2), 90, s);

    for (int i = 1; i < 4; i++) {
        float a = PI * i / 4.0f;
        P("coaster/support-small", NX(-2 + 2 * cosf(a)), 0, NZ(4 + 2 * sinf(a)), -a * RAD2DEG, s);
    }
    /* station side */
    P("coaster/station", 0.95f, 0, 0.1f, 90, 0.5f);
    P("coaster/ride-entrance", 1.05f, 0, 1.25f, 0, 0.45f);
    P("coaster/ride-exit", 1.05f, 0, -1.1f, 180, 0.45f);
    P("coaster/queue-straight", 1.05f, 0, 0.75f, 0, 0.45f);
    P("coaster/flowers", -1.25f, 0, 1.7f, 0, 0.5f);
    P("coaster/tree", 1.25f, 0, -1.75f, 0, 0.45f);
    P("coaster/trash", 0.65f, 0, 1.75f, 0, 0.5f);

    /* ride path along the track top */
    const float top = base + (-0.7f) * s + 0.01f;

    for (int i = 0; i < 24; i++) /* east straight, climbing */
    {
        float t = (float)i / 24.0f;
        RidePt(NX(0), top + up * t * t * (3 - 2 * t), NZ(4.0f * t));
    }

    for (int i = 0; i < 20; i++) /* far turn (elevated), centre (-2,4) */
    {
        float a = PI * (float)i / 20.0f;
        RidePt(NX(-2 + 2 * cosf(a)), top + up, NZ(4 + 2 * sinf(a)));
    }

    for (int i = 0; i < 24; i++) /* west straight, descending */
    {
        float t = (float)i / 24.0f;
        float h = 1 - t;
        RidePt(NX(-4), top + up * h * h * (3 - 2 * h), NZ(4 - 4.0f * t));
    }

    for (int i = 0; i < 20; i++) /* near turn, centre (-2,0) */
    {
        float a = PI + PI * (float)i / 20.0f;
        RidePt(NX(-2 + 2 * cosf(a)), top, NZ(2 * sinf(a)));
    }

    FinishRide();
    D->ride = RIDE_COASTER;
    D->rideModels[0] = train;
    D->rideModels[1] = car;
    D->rideCars = 4;
    D->rideScale = s * 0.8f;
    D->rideSpeed = 2.2f;
    D->rideSpacing = 0.52f;
    D->rideYawOffset = trainYaw;
#undef NX
#undef NZ
}

static void KartTrack(void) {
    /* 3x3 tiles of road forming a ring */
    P("roads/road-bend", -1, 0.002f, -1, 90, 1);
    P("roads/road-bend", 1, 0.002f, -1, 0, 1);
    P("roads/road-bend", 1, 0.002f, 1, 270, 1);
    P("roads/road-bend", -1, 0.002f, 1, 180, 1);
    P("roads/road-straight", 0, 0.002f, -1, 0, 1);
    P("roads/road-straight", 0, 0.002f, 1, 0, 1);
    P("roads/road-straight", -1, 0.002f, 0, 90, 1);
    P("roads/road-straight", 1, 0.002f, 0, 90, 1);
    P("coaster/grass", 0, 0, 0, 0, 1);
    P("roads/construction-barrier", -0.25f, 0, -0.2f, 0, 0.6f);
    P("roads/construction-cone", 0.25f, 0, 0.25f, 0, 0.8f);
    P("factory/warning-traffic", 0, 0, 0.1f, 0, 0.35f);
    P("platformer/flag", 0.3f, 0, -0.3f, 0, 0.35f);
    P("cars/cone", -0.3f, 0, 0.3f, 0, 0.35f);
    P("cars/box", 0.32f, 0, 0.0f, 20, 0.3f);
    P("cars/debris-tire", -0.1f, 0, -0.35f, 0, 0.35f);

    /* path: rounded square through tile centres, corner radius 0.5 */
    const float y = 0.02f;

    for (int i = 0; i < 8; i++) {
        RidePt(-0.5f + i / 8.0f, y, -1);
    }

    RideArc(0.5f, -0.5f, 0.5f, -PI / 2, 0, y, 8);

    for (int i = 0; i < 8; i++) {
        RidePt(1, y, -0.5f + i / 8.0f);
    }

    RideArc(0.5f, 0.5f, 0.5f, 0, PI / 2, y, 8);

    for (int i = 0; i < 8; i++) {
        RidePt(0.5f - i / 8.0f, y, 1);
    }

    RideArc(-0.5f, 0.5f, 0.5f, PI / 2, PI, y, 8);

    for (int i = 0; i < 8; i++) {
        RidePt(-1, y, 0.5f - i / 8.0f);
    }

    RideArc(-0.5f, -0.5f, 0.5f, PI, 1.5f * PI, y, 8);
    FinishRide();
    D->ride = RIDE_KARTS;
    D->rideModels[0] = "cars/kart-oobi";
    D->rideModels[1] = "cars/kart-oozi";
    D->rideModels[2] = "cars/kart-oopi";
    D->rideModels[3] = "cars/kart-ooli";
    D->rideCars = 4;
    D->rideScale = 0.22f;
    D->rideSpeed = 1.5f;
    D->rideSpacing = 1.4f;
}

static void ToyTrain(void) {
    Floor("holiday/floor-wood-snow", 2, 2, 1, 1, 0);
    const float r = 0.72f;
    const int segs = 12;

    for (int i = 0; i < segs; i++) {
        float a = 2 * PI * (i + 0.5f) / segs;
        float x = cosf(a) * r, z = sinf(a) * r;
        float yaw = -a * RAD2DEG; /* tangent orientation */
        P("holiday/trainset-rail-straight", x, 0.01f, z, yaw + 90, 0.78f);
    }

    for (int i = 0; i < 48; i++) {
        float a = 2 * PI * i / 48.0f;
        RidePt(cosf(a) * r, 0.03f, sinf(a) * r);
    }

    FinishRide();
    P("holiday/tree-decorated", 0, 0.01f, 0, 0, 0.28f);
    P("holiday/present-a-cube", 0.18f, 0.01f, 0.15f, 20, 0.35f);
    P("holiday/present-b-round", -0.18f, 0.01f, 0.12f, 0, 0.35f);
    P("holiday/lantern", 0.9f, 0, 0.9f, 0, 0.4f);
    P("holiday/lantern", -0.9f, 0, -0.9f, 0, 0.4f);
    P("holiday/candy-cane-red", -0.9f, 0, 0.9f, 0, 0.4f);
    P("holiday/candy-cane-green", 0.9f, 0, -0.9f, 0, 0.4f);
    D->ride = RIDE_TOYTRAIN;
    D->rideModels[0] = "holiday/train-locomotive";
    D->rideModels[1] = "holiday/train-wagon";
    D->rideModels[2] = "holiday/train-wagon-logs";
    D->rideModels[3] = "holiday/train-tender";
    D->rideCars = 4;
    D->rideScale = 0.6f;
    D->rideSpeed = 0.6f;
    D->rideSpacing = 0.42f;
    D->rideYawOffset = 90;
}

static void FenceRing(const char* model, float w, float h, float piece, float s, bool gap) {
    int nx = (int)(w / piece + 0.5f), nz = (int)(h / piece + 0.5f);

    for (int i = 0; i < nx; i++) {
        float x = -w / 2 + piece * (i + 0.5f);
        P(model, x, 0, -h / 2 + 0.05f, 0, s);

        if (!(gap && (i == nx / 2 || i == (nx - 1) / 2))) {
            P(model, x, 0, h / 2 - 0.05f, 0, s);
        }
    }

    for (int k = 0; k < nz; k++) {
        float z = -h / 2 + piece * (k + 0.5f);
        P(model, -w / 2 + 0.05f, 0, z, 90, s);
        P(model, w / 2 - 0.05f, 0, z, 90, s);
    }
}

/* ------------------------------------------------------------------ */
void DefsInit(void) {
    DEF_COUNT = 0;

    /* ============================ HOUSING ============================ */
    NewDef("house", "Suburban House", CAT_HOUSING, KIND_HOME, 1, 1, 450, 4);
    Desc(
        "A cosy family home for up to 4 residents. Each one looks a little "
        "different.");
    D->capacity = 4;
    D->scale = 0.66f;
    D->beauty = 0.5f;
    D->lightRadius = 1.6f;

    for (char c = 'a'; c <= 'u'; c++) {
        Var(TextFormat("suburban/building-type-%c", c));
    }

    Prev("suburban/building-type-a");

    NewDef("treehouse", "Tree House", CAT_HOUSING, KIND_HOME, 1, 1, 380, 3);
    Desc("Rustic living among the leaves. Nature lovers adore it. Houses 2.");
    D->capacity = 2;
    D->beauty = 1.5f;
    D->tags = TAG_NATURE;
    D->lightRadius = 1.2f;
    P("forest/patch-grass", 0, 0, 0, 0, 1);
    P("forest/building-platform", 0, 0.08f, 0, 0, 0.55f);
    P("forest/building-structure", 0, 0.08f, 0, 0, 0.55f);
    P("forest/building-roof", 0, 0.08f, 0, 0, 0.55f);
    P("forest/ladder", 0.0f, 0.08f, 0.33f, 0, 0.55f);
    P("forest/tree", -0.36f, 0.08f, -0.3f, 0, 0.35f);
    Prev("forest/building-structure");

    NewDef("shack", "Beach Shack", CAT_HOUSING, KIND_HOME, 1, 1, 320, 2);
    Desc(
        "A breezy pirate-style shack on stilts. Houses 3. Looks best by the "
        "sea.");
    D->capacity = 3;
    D->beauty = 1.0f;
    D->tags = TAG_WATER;
    D->lightRadius = 1.2f;
    P("pirate/patch-sand", 0, 0, 0, 0, 0.13f);
    P("pirate/structure-platform-small", 0, 0, 0, 0, 0.32f);
    P("pirate/structure", 0, 0, 0, 0, 0.32f);
    P("pirate/structure-roof", 0, 0, 0, 0, 0.32f);
    P("pirate/palm-bend", 0.35f, 0, -0.3f, 0, 0.22f);
    P("pirate/barrel", -0.35f, 0, 0.35f, 0, 0.18f);
    Prev("pirate/structure");

    NewDef("apartments", "Apartment Tower", CAT_HOUSING, KIND_HOME, 1, 1, 2200, 18);
    Desc("High-rise living for 14 residents. Unlocks at 40 citizens.");
    D->capacity = 14;
    D->scale = 0.72f;
    D->unlockPop = 40;
    D->beauty = -0.3f;
    D->lightRadius = 2.0f;

    for (char c = 'a'; c <= 'e'; c++) {
        Var(TextFormat("commercial/building-skyscraper-%c", c));
    }

    Prev("commercial/building-skyscraper-a");

    NewDef("habitat", "Space Habitat", CAT_HOUSING, KIND_HOME, 3, 3, 9000, 60);
    Desc(
        "A futuristic dome for 36 residents, some of them robots. Unlocks at 150 "
        "citizens.");
    D->capacity = 36;
    D->unlockPop = 150;
    D->tags = TAG_GEEK;
    D->beauty = 1.0f;
    D->lightRadius = 3.0f;
    D->lightColor = (Color){120, 200, 255, 255};
    P("space/room-small", 0, 0, -0.05f, 0, 0.245f);
    P("space/gate-door-window", 0, 0, 1.35f, 0, 0.24f);
    P("space/cables", -0.9f, 0, -0.9f, 0, 0.24f);
    P("characters/character-robot", 0.6f, 0.02f, 0.4f, 200, 0.45f);
    Prev("space/room-small");

    /* ============================ SHOPS ============================== */
    NewDef("shop", "Corner Shop", CAT_SHOPS, KIND_SHOP, 1, 1, 600, 6);
    Desc("Sells groceries and goodies. 3 jobs. Satisfies the urge to shop.");
    D->jobs = 3;
    D->capacity = 6;
    D->price = 14;
    D->scale = 0.9f;
    D->tags = TAG_SHOP;
    D->lightRadius = 1.6f;
    GAIN({NEED_SHOPPING, 55}, {NEED_HUNGER, 10}, {NEED_SOCIAL, 5});
    D->visitMinutes = 40;

    for (char c = 'a'; c <= 'n'; c++) {
        Var(TextFormat("commercial/building-%c", c));
    }

    Prev("commercial/building-a");

    NewDef("restaurant", "Restaurant", CAT_SHOPS, KIND_SHOP, 1, 1, 900, 9);
    Desc("Sit-down dining with parasols. Great food, good company. 4 jobs.");
    D->jobs = 4;
    D->capacity = 8;
    D->price = 22;
    D->tags = TAG_FOOD | TAG_SOCIAL;
    D->lightRadius = 1.8f;
    GAIN({NEED_HUNGER, 75}, {NEED_SOCIAL, 25}, {NEED_FUN, 5});
    D->visitMinutes = 70;
    P("commercial/building-c", 0, 0, -0.15f, 0, 0.75f);
    P("commercial/detail-awning-wide", 0, 0.32f, 0.22f, 0, 0.75f);
    P("commercial/detail-parasol-a", -0.3f, 0, 0.38f, 0, 0.6f);
    P("commercial/detail-parasol-b", 0.3f, 0, 0.38f, 0, 0.6f);
    Prev("commercial/detail-parasol-a");

    NewDef("foodstall", "Food Stall", CAT_SHOPS, KIND_SHOP, 1, 1, 250, 3);
    Desc("Burgers and fries on the go. Cheap and quick. 1 job.");
    D->jobs = 1;
    D->capacity = 4;
    D->price = 8;
    D->tags = TAG_FOOD;
    D->lightRadius = 1.2f;
    GAIN({NEED_HUNGER, 55});
    D->visitMinutes = 20;
    P("coaster/stall-food", 0, 0, -0.1f, 0, 0.55f);
    P("coaster/bench", 0.32f, 0, 0.35f, 0, 0.4f);
    P("coaster/trash", -0.35f, 0, 0.35f, 0, 0.4f);
    Prev("coaster/stall-food");

    NewDef("drinks", "Drinks Stand", CAT_SHOPS, KIND_SHOP, 1, 1, 220, 3);
    Desc("Lemonade, sodas and smoothies. Cheers people up a bit. 1 job.");
    D->jobs = 1;
    D->capacity = 4;
    D->price = 5;
    D->tags = TAG_FOOD;
    GAIN({NEED_HUNGER, 25}, {NEED_FUN, 10}, {NEED_SOCIAL, 8});
    D->visitMinutes = 15;
    P("coaster/stall-drinks", 0, 0, -0.1f, 0, 0.55f);
    P("coaster/flowers", 0.32f, 0, 0.35f, 0, 0.4f);
    Prev("coaster/stall-drinks");

    NewDef("toilets", "Public Toilets", CAT_SHOPS, KIND_SHOP, 1, 1, 200, 4);
    Desc("When nature calls. Citizens get very grumpy without these.");
    D->jobs = 1;
    D->capacity = 4;
    D->price = 1;
    GAIN({NEED_HYGIENE, 80});
    D->visitMinutes = 10;
    P("coaster/stall-toilets", 0, 0, -0.1f, 0, 0.55f);
    P("coaster/trash", 0.35f, 0, 0.35f, 0, 0.4f);
    Prev("coaster/stall-toilets");

    NewDef("info", "Info Kiosk", CAT_SHOPS, KIND_SHOP, 1, 1, 300, 3);
    Desc("Maps, souvenirs and gossip. A small shopping and social spot.");
    D->jobs = 1;
    D->capacity = 3;
    D->price = 6;
    D->tags = TAG_SHOP | TAG_SOCIAL;
    GAIN({NEED_SHOPPING, 30}, {NEED_SOCIAL, 15});
    D->visitMinutes = 15;
    P("coaster/stall-information", 0, 0, -0.1f, 0, 0.55f);
    P("coaster/bench", 0.3f, 0, 0.35f, 0, 0.4f);
    Prev("coaster/stall-information");

    NewDef("petshop", "Pet Shop", CAT_SHOPS, KIND_SHOP, 1, 1, 800, 7);
    Desc(
        "Adopt a cube pet! Animal lovers bring home a companion that follows "
        "them around.");
    D->jobs = 2;
    D->capacity = 4;
    D->price = 40;
    D->tags = TAG_ANIMAL | TAG_SHOP;
    D->service = SERVICE_PETS;
    GAIN({NEED_SHOPPING, 40}, {NEED_FUN, 20});
    D->visitMinutes = 40;
    D->lightRadius = 1.4f;
    P("commercial/building-e", 0, 0, -0.18f, 0, 0.72f);
    P("pets/animal-dog", -0.25f, 0, 0.36f, 20, 0.12f);
    P("pets/animal-cat", 0.25f, 0, 0.36f, -20, 0.12f);
    P("pets/animal-bunny", 0.0f, 0, 0.42f, 0, 0.1f);
    Prev("pets/animal-dog");

    NewDef("market", "Holiday Market", CAT_SEASONAL, KIND_SHOP, 2, 2, 1600, 10);
    Desc("Festive stalls with presents and treats. Extra popular in winter.");
    D->jobs = 3;
    D->capacity = 12;
    D->price = 16;
    D->tags = TAG_SHOP | TAG_FESTIVE | TAG_SOCIAL;
    D->lightRadius = 2.5f;
    D->lightColor = (Color){255, 160, 90, 255};
    GAIN({NEED_SHOPPING, 50}, {NEED_FUN, 25}, {NEED_SOCIAL, 20}, {NEED_HUNGER, 15});
    D->visitMinutes = 60;
    Floor("holiday/floor-stone", 2, 2, 1, 1, 0);
    P("holiday/cabin-wall", -0.5f, 0, -1.15f, 0, 0.5f);
    P("holiday/cabin-wall-wreath", 0.0f, 0, -1.15f, 0, 0.5f);
    P("holiday/cabin-window-a", 0.5f, 0, -1.15f, 0, 0.5f);
    P("holiday/tree-decorated", 0, 0, -0.35f, 0, 0.3f);
    P("holiday/present-a-cube", -0.55f, 0, 0.0f, 15, 0.4f);
    P("holiday/present-b-rectangle", -0.6f, 0, 0.35f, -10, 0.4f);
    P("holiday/present-a-round", 0.55f, 0, 0.1f, 0, 0.4f);
    P("holiday/gingerbread-man", 0.5f, 0, 0.55f, 0, 0.4f);
    P("holiday/gingerbread-woman", 0.7f, 0, 0.5f, 0, 0.4f);
    P("holiday/lantern", -0.85f, 0, 0.85f, 0, 0.4f);
    P("holiday/lantern", 0.85f, 0, 0.85f, 0, 0.4f);
    P("holiday/bench", 0, 0, 0.65f, 0, 0.4f);
    P("holiday/snowman", -0.75f, 0, -0.6f, 30, 0.35f);
    Prev("holiday/present-a-cube");

    /* ============================ INDUSTRY =========================== */
    NewDef("factory", "Factory", CAT_INDUSTRY, KIND_WORK, 2, 2, 1400, 10);
    Desc("Makes goods for export: steady income from 10 jobs, but it pollutes.");
    D->jobs = 10;
    D->scale = 0.9f;
    D->pollution = 3.0f;
    D->radius = 5;
    D->income = 3.2f;
    D->beauty = -1.5f;
    D->tags = TAG_WORK;
    D->lightRadius = 2.0f;

    for (char c = 'a'; c <= 't'; c++) {
        Var(TextFormat("industrial/building-%c", c));
    }

    Prev("industrial/building-a");

    NewDef("robotics", "Robotics Plant", CAT_INDUSTRY, KIND_WORK, 2, 2, 3200, 16);
    Desc("Robot arms and conveyors. Clean, high-tech and profitable. 12 jobs.");
    D->jobs = 12;
    D->pollution = 0.8f;
    D->radius = 3;
    D->income = 4.6f;
    D->unlockPop = 30;
    D->tags = TAG_GEEK | TAG_WORK;
    D->lightRadius = 2.0f;
    D->lightColor = (Color){140, 220, 255, 255};
    Floor("factory/floor", 2, 2, 0.5f, 0.5f, 0);
    P("factory/structure-wall", -0.5f, 0, -0.9f, 0, 0.5f);
    P("factory/structure-window", 0.5f, 0, -0.9f, 0, 0.5f);
    P("factory/structure-wall", -0.9f, 0, -0.25f, 90, 0.5f);
    P("factory/structure-wall", 0.9f, 0, -0.25f, 90, 0.5f);
    P("factory/machine", -0.45f, 0, -0.45f, 0, 0.42f);
    PA("factory/robot-arm-a", 0.45f, 0, -0.4f, 0, 0.42f, ANIM_SPIN, 50);
    PA("factory/robot-arm-b", -0.45f, 0, 0.35f, 0, 0.42f, ANIM_SPIN, -70);
    P("factory/conveyor-long", 0.4f, 0, 0.3f, 90, 0.42f);
    P("factory/box-small", 0.4f, 0.17f, 0.15f, 10, 0.4f);
    P("factory/box-large", 0.75f, 0, 0.75f, 0, 0.4f);
    PA("factory/cog-a", 0.85f, 0.4f, -0.9f, 90, 0.4f, ANIM_NONE, 0);
    P("factory/warning-orange", 0.0f, 0, 0.8f, 0, 0.4f);
    P("factory/screen-wide", -0.1f, 0, -0.75f, 0, 0.4f);
    Prev("factory/robot-arm-a");

    NewDef("mine", "Crystal Mine", CAT_INDUSTRY, KIND_WORK, 3, 3, 4500, 22);
    Desc(
        "Dig deep for treasure. Very profitable, noisy, and a little dusty. 14 "
        "jobs.");
    D->jobs = 14;
    D->pollution = 2.0f;
    D->radius = 4;
    D->income = 5.5f;
    D->unlockPop = 60;
    D->tags = TAG_WORK;
    D->lightRadius = 2.0f;
    D->lightColor = (Color){255, 170, 80, 255};
    P("cave/room-small", 0, 0, 0, 0, 0.245f);
    P("cave/gate-overhang", 0, 0, 1.35f, 0, 0.24f);
    P("factory/crane-magnet", -0.8f, 0, -0.6f, 0, 0.45f);
    P("dungeon/chest", 0.4f, 0.0f, -0.4f, 30, 0.4f);
    P("dungeon/coin", 0.15f, 0.0f, -0.6f, 0, 0.4f);
    P("dungeon/barrel", 0.8f, 0.0f, 0.6f, 0, 0.4f);
    P("factory/box-wide", -0.6f, 0, 0.7f, 0, 0.4f);
    P("characters/character-worker", 0.2f, 0, 0.3f, 160, 0.45f);
    Prev("cave/room-small");

    NewDef("shipyard", "Shipping Yard", CAT_INDUSTRY, KIND_WORK, 2, 2, 2600, 14);
    Desc("Containers in, containers out. Good income, ugly views. 8 jobs.");
    D->jobs = 8;
    D->pollution = 1.8f;
    D->income = 4.0f;
    D->unlockPop = 20;
    D->beauty = -1.0f;
    D->tags = TAG_WORK;
    Floor("factory/floor", 2, 2, 1.0f, 0.5f, 0);
    P("industrial/shipping-container-a", -0.45f, 0, -0.5f, 0, 0.85f);
    P("industrial/shipping-container-b", -0.45f, 0.42f, -0.5f, 0, 0.85f);
    P("industrial/shipping-container-c", 0.45f, 0, -0.5f, 0, 0.85f);
    P("industrial/shipping-container-a", 0.45f, 0, 0.3f, 90, 0.85f);
    P("factory/crane", -0.55f, 0, 0.45f, 0, 0.5f);
    P("industrial/detail-tank", 0.65f, 0, 0.8f, 0, 0.7f);
    Prev("industrial/shipping-container-a");

    NewDef("windmill", "Wind Turbine", CAT_INDUSTRY, KIND_ENERGY, 1, 1, 900, 3);
    Desc(
        "Clean energy sold to the grid: +income and it offsets pollution "
        "nearby.");
    D->income = 30;
    D->pollution = -1.0f;
    D->radius = 4;
    D->scale = 0.7f;
    Var("industrial/windmill");
    Prev("industrial/windmill");

    NewDef("solar", "Solar Farm", CAT_INDUSTRY, KIND_ENERGY, 2, 2, 1600, 4);
    Desc(
        "Rows of panels that soak up sunshine. Income during the day, no "
        "pollution.");
    D->income = 55;
    D->pollution = -0.5f;
    D->radius = 3;
    P("industrial/solar-panel-landscape-group", -0.45f, 0, -0.45f, 0, 0.8f);
    P("industrial/solar-panel-landscape-group", 0.45f, 0, -0.45f, 0, 0.8f);
    P("industrial/solar-panel-portrait-group", -0.45f, 0, 0.45f, 0, 0.8f);
    P("industrial/solar-panel-portrait-group", 0.45f, 0, 0.45f, 0, 0.8f);
    Prev("industrial/solar-panel-landscape-group");

    NewDef("watertower", "Water Tower", CAT_SERVICES, KIND_SERVICE, 1, 1, 700, 5);
    Desc(
        "Fresh water nearby keeps homes clean: residents recover hygiene "
        "faster.");
    D->service = SERVICE_WATER;
    D->radius = 8;
    D->scale = 0.75f;
    Var("industrial/water-tower");
    Prev("industrial/water-tower");

    /* ============================ FUN ================================ */
    struct {
        const char *id, *name, *style, *train, *car, *desc;
        int cost, unlock;
        float yaw;
    } coasters[] = {
        {"coaster_steel", "Steel Coaster", "steel", "coaster/coaster-train-front",
         "coaster/coaster-train", "A classic steel coaster with a big camel-back hill.", 5200, 0,
         0},
        {"coaster_wood", "Wooden Coaster", "wood", "coaster/coaster-train-wooden",
         "coaster/coaster-train-wooden", "Rickety, creaky, utterly thrilling.", 4600, 25, 0},
        {"coaster_mouse", "Wild Mouse", "mouse", "coaster/coaster-train-safety",
         "coaster/coaster-train-safety", "Tight turns and little cars. Family fun.", 3800, 0, 0},
        {"coaster_flume", "Log Flume", "flume", "coaster/train-log-flume",
         "coaster/train-log-flume", "Splash! Cools people down and they love it.", 4200, 15, 0},
        {"coaster_hanging", "Hanging Coaster", "hanging", "coaster/coaster-train-hanging",
         "coaster/coaster-train-hanging", "Feet dangling, hearts racing.", 6500, 60, 0},
        {"coaster_monorail", "Monorail Tour", "monorail", "coaster/train-monorail",
         "coaster/train-monorail", "A gentle scenic tour above the park.", 3500, 35, 0},
    };

    for (size_t i = 0; i < sizeof(coasters) / sizeof(coasters[0]); i++) {
        NewDef(coasters[i].id, coasters[i].name, CAT_FUN, KIND_VENUE, 3, 4, coasters[i].cost,
               coasters[i].cost / 120);
        Desc(coasters[i].desc);
        D->jobs = 3;
        D->capacity = 12;
        D->price = 30;
        D->unlockPop = coasters[i].unlock;
        D->tags =
            TAG_THRILL | TAG_SOCIAL | (strcmp(coasters[i].style, "flume") == 0 ? TAG_WATER : 0);
        GAIN({NEED_FUN, 85}, {NEED_SOCIAL, 15});
        D->visitMinutes = 45;
        D->beauty = 1.0f;
        D->lightRadius = 2.5f;
        D->lightColor = (Color){255, 120, 200, 255};

        if (strcmp(coasters[i].style, "monorail") == 0) {
            D->gain[NEED_FUN] = 50;
            D->gain[NEED_COMFORT] = 25;
            D->tags = TAG_NATURE | TAG_SOCIAL;
        }

        Coaster(coasters[i].style, coasters[i].train, coasters[i].car, coasters[i].yaw);
        Prev(TextFormat("coaster/coaster-%s-looping", coasters[i].style));
        D->preview = Dup(D->preview);
    }

    NewDef("karts", "Go-Kart Track", CAT_FUN, KIND_VENUE, 3, 3, 3000, 20);
    Desc("Vroom vroom! Little karts race laps around a mini road circuit.");
    D->jobs = 2;
    D->capacity = 8;
    D->price = 18;
    D->tags = TAG_THRILL | TAG_SPORT;
    GAIN({NEED_FUN, 70}, {NEED_SOCIAL, 10});
    D->visitMinutes = 35;
    D->beauty = -0.3f;
    KartTrack();
    Prev("cars/kart-oobi");

    NewDef("toytrain", "Toy Train Ride", CAT_SEASONAL, KIND_VENUE, 2, 2, 1200, 8);
    Desc("A little steam train circling a decorated tree. Magical in winter.");
    D->jobs = 1;
    D->capacity = 6;
    D->price = 8;
    D->tags = TAG_FESTIVE | TAG_SOCIAL;
    GAIN({NEED_FUN, 45}, {NEED_COMFORT, 15});
    D->visitMinutes = 25;
    D->beauty = 2.0f;
    D->lightRadius = 1.8f;
    ToyTrain();
    Prev("holiday/train-locomotive");

    NewDef("arcade", "Arcade Hall", CAT_FUN, KIND_VENUE, 2, 2, 2400, 14);
    Desc("Pinball, claw machines and dance-offs. Geeks can't stay away. 3 jobs.");
    D->jobs = 3;
    D->capacity = 10;
    D->price = 15;
    D->tags = TAG_GEEK | TAG_SOCIAL;
    GAIN({NEED_FUN, 65}, {NEED_SOCIAL, 20});
    D->visitMinutes = 60;
    D->lightRadius = 2.4f;
    D->lightColor = (Color){200, 120, 255, 255};
    Floor("arcade/floor", 2, 2, 0.5f, 0.5f, 0);

    for (int i = 0; i < 4; i++) {
        P("arcade/wall", -0.75f + 0.5f * i, 0, -0.92f, 0, 0.5f);
    }

    for (int i = 0; i < 3; i++) {
        P("arcade/wall", -0.92f, 0, -0.5f + 0.5f * i, 90, 0.5f);
    }

    P("arcade/wall-window", 0.92f, 0, -0.5f, 90, 0.5f);
    P("arcade/wall", 0.92f, 0, 0.0f, 90, 0.5f);
    P("arcade/arcade-machine", -0.6f, 0, -0.7f, 0, 0.5f);
    P("arcade/arcade-machine", -0.3f, 0, -0.7f, 0, 0.5f);
    P("arcade/pinball", 0.05f, 0, -0.65f, 0, 0.5f);
    P("arcade/claw-machine", 0.45f, 0, -0.68f, 0, 0.5f);
    P("arcade/dance-machine", -0.62f, 0, 0.05f, 90, 0.5f);
    P("arcade/air-hockey", 0.1f, 0, 0.0f, 0, 0.5f);
    P("arcade/basketball-game", 0.68f, 0, -0.1f, 270, 0.5f);
    PA("arcade/prize-wheel", 0.7f, 0, 0.45f, 270, 0.5f, ANIM_NONE, 0);
    P("arcade/vending-machine", -0.68f, 0, 0.6f, 90, 0.5f);
    P("arcade/gambling-machine", -0.3f, 0, 0.55f, 180, 0.5f);
    P("arcade/cash-register", 0.3f, 0, 0.65f, 0, 0.5f);
    P("arcade/ticket-machine", 0.05f, 0, 0.7f, 180, 0.5f);
    P("arcade/prizes", 0.45f, 0, 0.75f, 0, 0.5f);
    P("arcade/character-gamer", -0.3f, 0, -0.38f, 180, 0.45f);
    P("arcade/character-employee", 0.3f, 0, 0.85f, 180, 0.45f);
    Prev("arcade/arcade-machine");

    NewDef("skatepark", "Skate Park", CAT_FUN, KIND_VENUE, 3, 3, 2000, 10);
    Desc("Half-pipes, rails and bowls. Free to use, beloved by athletes.");
    D->jobs = 1;
    D->capacity = 12;
    D->price = 0;
    D->tags = TAG_SPORT | TAG_SOCIAL;
    GAIN({NEED_FUN, 55}, {NEED_SOCIAL, 20});
    D->visitMinutes = 50;
    D->beauty = 0.3f;
    Floor("skate/floor-concrete", 3, 3, 0.75f, 0.75f, 0);
    P("skate/half-pipe", -0.75f, 0, -1.1f, 0, 0.75f);
    P("skate/half-pipe", 0.0f, 0, -1.1f, 0, 0.75f);
    P("skate/half-pipe", 0.75f, 0, -1.1f, 0, 0.75f);
    P("skate/bowl-corner-outer", -1.1f, 0, 0.75f, 90, 0.75f);
    P("skate/ramp", 1.1f, 0, 0.0f, 270, 0.75f);
    P("skate/rail-low", 0.0f, 0, 0.2f, 90, 0.75f);
    P("skate/obstacle-box-grind", -0.6f, 0, 0.0f, 0, 0.75f);
    P("skate/steps-rail", 0.75f, 0, 0.9f, 180, 0.75f);
    P("skate/benches", -0.2f, 0, 1.3f, 180, 0.6f);
    P("skate/fence", 1.35f, 0, -0.75f, 90, 0.75f);
    P("skate/character-skate-boy", 0.3f, 0, -0.35f, 30, 0.45f);
    P("skate/character-skate-girl", -0.5f, 0, 0.55f, 200, 0.45f);
    P("skate/skateboard", 0.6f, 0, 0.45f, 40, 0.5f);
    P("skate/scooter", -1.2f, 0, -0.2f, 90, 0.5f);
    Prev("skate/half-pipe");

    NewDef("arena", "Gladiator Arena", CAT_FUN, KIND_VENUE, 3, 3, 4200, 24);
    Desc(
        "Knights clash for glory while crowds cheer. Big fun, big social buzz. 4 "
        "jobs.");
    D->jobs = 4;
    D->capacity = 20;
    D->price = 25;
    D->tags = TAG_SPORT | TAG_SOCIAL | TAG_THRILL;
    D->unlockPop = 50;
    GAIN({NEED_FUN, 70}, {NEED_SOCIAL, 35});
    D->visitMinutes = 90;
    D->beauty = 1.0f;
    D->lightRadius = 3.0f;
    Floor("arena/floor", 3, 3, 0.75f, 0.75f, 0);

    for (int i = 0; i < 4; i++) {
        P("arena/wall", -1.125f + 0.75f * i, 0, -1.35f, 0, 0.75f);
    }

    for (int i = 0; i < 4; i++) {
        P("arena/wall", -1.35f, 0, -1.125f + 0.75f * i, 90, 0.75f);
    }

    for (int i = 0; i < 4; i++) {
        P("arena/wall", 1.35f, 0, -1.125f + 0.75f * i, 90, 0.75f);
    }

    P("arena/wall", -1.125f, 0, 1.35f, 0, 0.75f);
    P("arena/wall-gate", 0.0f, 0, 1.35f, 0, 0.75f);
    P("arena/wall", 1.125f, 0, 1.35f, 0, 0.75f);
    P("arena/statue", 0, 0, -0.3f, 0, 0.55f);
    P("arena/banner", -0.75f, 0, -1.15f, 0, 0.6f);
    P("arena/banner", 0.75f, 0, -1.15f, 0, 0.6f);
    P("arena/weapon-rack", -1.0f, 0, 0.3f, 90, 0.6f);
    P("arena/trophy", 1.0f, 0, -0.9f, 0, 0.6f);
    P("arena/column", -1.0f, 0, -1.0f, 0, 0.6f);
    P("arena/column", 1.0f, 0, 1.0f, 0, 0.6f);
    P("arena/character-soldier", -0.35f, 0, 0.35f, 60, 0.5f);
    P("characters/character-knight", 0.35f, 0, 0.35f, 240, 0.5f);
    Prev("arena/statue");

    NewDef("dungeon", "Dungeon Escape", CAT_FUN, KIND_VENUE, 2, 2, 2200, 12);
    Desc("Find the key, dodge the traps, beat the orc. An escape-room adventure.");
    D->jobs = 2;
    D->capacity = 6;
    D->price = 20;
    D->tags = TAG_GEEK | TAG_SPOOKY | TAG_THRILL;
    D->unlockPop = 20;
    GAIN({NEED_FUN, 70}, {NEED_SOCIAL, 15});
    D->visitMinutes = 60;
    D->lightRadius = 1.6f;
    D->lightColor = (Color){255, 140, 60, 255};
    Floor("dungeon/floor", 2, 2, 0.5f, 0.5f, 0);

    for (int i = 0; i < 4; i++) {
        P("dungeon/wall", -0.75f + 0.5f * i, 0, -0.75f, 0, 0.5f);
    }

    P("dungeon/wall", -0.75f, 0, -0.25f, 90, 0.5f);
    P("dungeon/wall-half", -0.75f, 0, 0.25f, 90, 0.5f);
    P("dungeon/wall", 0.75f, 0, -0.25f, 90, 0.5f);
    P("dungeon/wall-opening", 0.75f, 0, 0.25f, 90, 0.5f);
    P("dungeon/chest", 0.3f, 0, -0.35f, 0, 0.5f);
    P("dungeon/barrel", -0.4f, 0, -0.35f, 0, 0.5f);
    P("dungeon/trap", 0.0f, 0, 0.1f, 0, 0.5f);
    P("dungeon/table", -0.3f, 0, 0.4f, 0, 0.5f);
    P("dungeon/banner", 0.0f, 0, -0.5f, 0, 0.5f);
    PA("dungeon/key", 0.35f, 0.15f, 0.35f, 0, 0.5f, ANIM_SPIN, 90);
    P("dungeon/character-orc", -0.1f, 0, -0.1f, 30, 0.45f);
    P("dungeon/character-human", 0.3f, 0, 0.6f, 200, 0.45f);
    P("dungeon/potion", -0.3f, 0.2f, 0.4f, 0, 0.5f);
    Prev("dungeon/chest");

    NewDef("campsite", "Campsite", CAT_FUN, KIND_VENUE, 2, 2, 900, 4);
    Desc("Tents, archery and fresh air. A cheap nature escape.");
    D->jobs = 1;
    D->capacity = 8;
    D->price = 6;
    D->tags = TAG_NATURE | TAG_SPORT;
    GAIN({NEED_FUN, 40}, {NEED_COMFORT, 30}, {NEED_ENERGY, 10});
    D->visitMinutes = 80;
    D->beauty = 2.0f;
    Floor("forest/patch-grass", 2, 2, 1, 1, 0);
    P("forest/tent", -0.45f, 0.1f, -0.4f, 20, 0.5f);
    P("forest/target", 0.6f, 0.1f, -0.6f, 0, 0.5f);
    P("forest/tree-high", -0.75f, 0.1f, 0.6f, 0, 0.4f);
    P("forest/tree", 0.8f, 0.1f, 0.75f, 0, 0.4f);
    P("forest/flag", 0.1f, 0.1f, -0.75f, 0, 0.5f);
    P("forest/stones", 0.1f, 0.1f, 0.25f, 0, 0.5f);
    P("forest/rocks-low", -0.2f, 0.1f, 0.75f, 0, 0.5f);
    P("forest/character-archer", 0.25f, 0.1f, -0.05f, 160, 0.45f);
    P("forest/plant", 0.5f, 0.1f, 0.3f, 0, 0.5f);
    Prev("forest/tent");

    NewDef("pirateship", "Swinging Pirate Ship", CAT_FUN, KIND_VENUE, 3, 3, 3600, 18);
    Desc("Yo-ho! A huge ship swings back and forth. Screams guaranteed.");
    D->jobs = 2;
    D->capacity = 14;
    D->price = 22;
    D->tags = TAG_THRILL | TAG_WATER | TAG_SOCIAL;
    D->unlockPop = 25;
    GAIN({NEED_FUN, 75}, {NEED_SOCIAL, 15});
    D->visitMinutes = 40;
    D->beauty = 1.0f;
    D->waterOk = true;
    P("pirate/patch-sand", 0, 0, 0, 0, 0.42f);
    P("pirate/structure-platform", -1.0f, 0, 0, 90, 0.35f);
    P("pirate/structure-platform", 1.0f, 0, 0, 90, 0.35f);
    PA("pirate/ship-pirate-small", 0, 0.25f, 0, 90, 0.2f, ANIM_SWAY, 1.6f);
    P("pirate/flag-pirate-high", 1.2f, 0, -1.2f, 0, 0.3f);
    P("pirate/palm-detailed-bend", -1.2f, 0, 1.1f, 0, 0.3f);
    P("pirate/barrel", 1.15f, 0, 1.15f, 0, 0.2f);
    P("pirate/chest", -1.1f, 0, -1.15f, 30, 0.2f);
    P("pirate/cannon", 0.85f, 0, 1.2f, 180, 0.2f);
    Prev("pirate/ship-pirate-small");

    NewDef("haunted", "Haunted Graveyard", CAT_FUN, KIND_VENUE, 3, 3, 2800, 12);
    Desc("Ghosts drift between crooked graves. Spooky fans flock here at night.");
    D->jobs = 2;
    D->capacity = 12;
    D->price = 14;
    D->tags = TAG_SPOOKY | TAG_THRILL;
    GAIN({NEED_FUN, 60}, {NEED_SOCIAL, 10});
    D->visitMinutes = 50;
    D->beauty = 0.2f;
    D->lightRadius = 2.0f;
    D->lightColor = (Color){120, 255, 160, 255};

    for (int i = 0; i < 4; i++) {
        P("graveyard/iron-fence", -1.125f + 0.75f * i, 0, -1.4f, 0, 0.75f);
    }

    for (int i = 0; i < 4; i++) {
        P("graveyard/iron-fence", -1.4f, 0, -1.125f + 0.75f * i, 90, 0.75f);
        P("graveyard/iron-fence", 1.4f, 0, -1.125f + 0.75f * i, 90, 0.75f);
    }

    P("graveyard/iron-fence", -1.125f, 0, 1.4f, 0, 0.75f);
    P("graveyard/iron-fence-border-gate", 0, 0, 1.4f, 0, 0.75f);
    P("graveyard/iron-fence", 1.125f, 0, 1.4f, 0, 0.75f);
    P("graveyard/crypt", 0, 0, -0.8f, 0, 0.75f);
    P("graveyard/gravestone-cross", -0.8f, 0, -0.3f, 0, 0.6f);
    P("graveyard/gravestone-round", -0.4f, 0, 0.2f, 10, 0.6f);
    P("graveyard/gravestone-broken", 0.6f, 0, -0.2f, -10, 0.6f);
    P("graveyard/gravestone-decorative", 0.9f, 0, 0.4f, 0, 0.6f);
    P("graveyard/grave", -0.85f, 0, 0.6f, 0, 0.6f);
    P("graveyard/pine-crooked", 1.0f, 0, -1.0f, 0, 0.5f);
    P("graveyard/pumpkin-carved", 0.45f, 0, 0.9f, 0, 0.6f);
    P("graveyard/lantern-candle", -0.45f, 0, 0.95f, 0, 0.6f);
    P("graveyard/fire-basket", -1.0f, 0, -1.0f, 0, 0.6f);
    PA("graveyard/character-ghost", -0.2f, 0.1f, -0.2f, 0, 0.5f, ANIM_BOB, 1.5f);
    PA("graveyard/character-ghost", 0.5f, 0.15f, 0.5f, 140, 0.45f, ANIM_BOB, 1.1f);
    P("graveyard/character-vampire", 0.2f, 0, -0.5f, 200, 0.45f);
    P("graveyard/character-skeleton", -0.6f, 0, 0.1f, 90, 0.45f);
    P("graveyard/character-zombie", 0.85f, 0, -0.75f, 240, 0.45f);
    Prev("graveyard/character-ghost");

    NewDef("spacemuseum", "Space Museum", CAT_FUN, KIND_VENUE, 3, 3, 6000, 30);
    Desc("Rockets, lasers and real aliens (probably). Geeks' paradise. 5 jobs.");
    D->jobs = 5;
    D->capacity = 20;
    D->price = 28;
    D->tags = TAG_GEEK | TAG_SOCIAL;
    D->unlockPop = 100;
    GAIN({NEED_FUN, 70}, {NEED_SOCIAL, 15}, {NEED_COMFORT, 10});
    D->visitMinutes = 90;
    D->beauty = 1.5f;
    D->lightRadius = 3.0f;
    D->lightColor = (Color){120, 180, 255, 255};
    P("space/room-large", 0, 0, 0, 0, 0.148f);
    P("space/gate-lasers", 0, 0, 1.35f, 0, 0.24f);
    P("characters/character-alien", -0.5f, 0.02f, -0.3f, 30, 0.5f);
    P("characters/character-robot", 0.5f, 0.02f, -0.4f, 330, 0.5f);
    PA("factory/robot-arm-a", 0.0f, 0.02f, -0.8f, 0, 0.45f, ANIM_SPIN, 40);
    Prev("space/room-large");

    NewDef("cavetour", "Crystal Cave Tour", CAT_FUN, KIND_VENUE, 3, 3, 3800, 16);
    Desc("A guided walk through glittering caverns. Nature and wonder.");
    D->jobs = 3;
    D->capacity = 14;
    D->price = 18;
    D->tags = TAG_NATURE | TAG_SPOOKY;
    D->unlockPop = 45;
    GAIN({NEED_FUN, 55}, {NEED_COMFORT, 25});
    D->visitMinutes = 60;
    D->beauty = 1.0f;
    D->lightRadius = 2.5f;
    D->lightColor = (Color){150, 120, 255, 255};
    P("cave/room-large-variation", 0, 0, 0, 0, 0.148f);
    P("cave/gate-rock", 0, 0, 1.38f, 0, 0.22f);
    P("cave/ladder", -1.0f, 0, -1.0f, 0, 0.22f);
    Prev("cave/room-large-variation");

    NewDef("playground", "Obstacle Playground", CAT_FUN, KIND_VENUE, 2, 2, 1100, 5);
    Desc("Springs, ladders and coins to collect. Free fun for everyone.");
    D->jobs = 0;
    D->capacity = 10;
    D->price = 0;
    D->tags = TAG_SPORT | TAG_SOCIAL;
    GAIN({NEED_FUN, 40}, {NEED_SOCIAL, 15});
    D->visitMinutes = 40;
    D->beauty = 1.2f;
    P("platformer/block-grass-low-large", -0.5f, 0, -0.5f, 0, 0.45f);
    P("platformer/block-grass-low", 0.5f, 0, -0.5f, 0, 0.45f);
    P("platformer/block-grass", 0.5f, 0, -0.5f, 0, 0.3f);
    P("platformer/platform-ramp", -0.5f, 0, 0.45f, 0, 0.45f);
    P("platformer/ladder", 0.25f, 0, -0.25f, 0, 0.4f);
    P("platformer/spring", 0.55f, 0, 0.4f, 0, 0.4f);
    P("platformer/flag", 0.75f, 0.3f, -0.75f, 0, 0.4f);
    PA("platformer/coin-gold", -0.45f, 0.45f, -0.45f, 0, 0.4f, ANIM_SPIN, 120);
    PA("platformer/coin-silver", 0.0f, 0.3f, 0.3f, 0, 0.4f, ANIM_SPIN, 140);
    PA("platformer/star", 0.5f, 0.55f, -0.5f, 0, 0.4f, ANIM_SPIN, 90);
    PA("platformer/heart", -0.1f, 0.35f, -0.7f, 0, 0.35f, ANIM_BOB, 2.0f);
    P("platformer/character-oobi", -0.2f, 0, 0.1f, 160, 0.4f);
    P("platformer/character-oopi", 0.25f, 0, 0.7f, 220, 0.4f);
    Prev("platformer/star");

    NewDef("petzoo", "Petting Zoo", CAT_FUN, KIND_VENUE, 3, 3, 2500, 14);
    Desc("Cube animals roam inside a fenced meadow. Animal lovers' favourite.");
    D->jobs = 2;
    D->capacity = 12;
    D->price = 12;
    D->tags = TAG_ANIMAL | TAG_NATURE;
    GAIN({NEED_FUN, 55}, {NEED_COMFORT, 20});
    D->visitMinutes = 50;
    D->beauty = 2.0f;
    Floor("coaster/grass", 3, 3, 1, 1, 0);
    FenceRing("platformer/fence-straight", 3, 3, 0.75f, 0.42f, true);
    P("graveyard/hay-bale", -0.9f, 0, -0.9f, 0, 0.6f);
    P("graveyard/hay-bale-bundled", 0.9f, 0, -0.95f, 30, 0.6f);
    P("platformer/flowers", 0.9f, 0, 0.9f, 0, 0.5f);
    P("coaster/tree", -1.0f, 0, 0.9f, 0, 0.45f);
    D->ride = RIDE_PETS;
    Prev("pets/animal-elephant");

    NewDef("park", "Pocket Park", CAT_PARKS, KIND_VENUE, 1, 1, 150, 1);
    Desc("A bench, a tree and some flowers. Free place to relax and chat.");
    D->capacity = 4;
    D->price = 0;
    D->tags = TAG_NATURE | TAG_SOCIAL;
    D->beauty = 2.5f;
    D->radius = 3;
    GAIN({NEED_COMFORT, 40}, {NEED_SOCIAL, 20}, {NEED_ENERGY, 5});
    D->visitMinutes = 30;
    P("coaster/grass", 0, 0, 0, 0, 1);
    P("coaster/bench", 0, 0, 0.25f, 180, 0.45f);
    P("suburban/tree-large", -0.25f, 0, -0.2f, 0, 0.55f);
    P("coaster/flowers", 0.3f, 0, -0.25f, 0, 0.45f);
    Prev("coaster/bench");

    NewDef("plaza", "Statue Plaza", CAT_PARKS, KIND_VENUE, 2, 2, 900, 4);
    Desc(
        "A grand plaza with a statue. Citizens meet friends here. Big beauty "
        "boost.");
    D->capacity = 12;
    D->price = 0;
    D->tags = TAG_SOCIAL;
    D->beauty = 4.0f;
    D->radius = 5;
    GAIN({NEED_SOCIAL, 40}, {NEED_COMFORT, 35});
    D->visitMinutes = 35;
    D->lightRadius = 2.0f;
    Floor("arena/floor-detail", 2, 2, 1, 1, 0);
    P("arena/statue", 0, 0, 0, 0, 0.7f);
    P("coaster/bench", -0.6f, 0, 0.0f, 90, 0.45f);
    P("coaster/bench", 0.6f, 0, 0.0f, 270, 0.45f);
    P("platformer/flowers-tall", -0.75f, 0, -0.75f, 0, 0.5f);
    P("platformer/flowers-tall", 0.75f, 0, -0.75f, 0, 0.5f);
    P("graveyard/lightpost-single", -0.75f, 0, 0.75f, 0, 0.32f);
    P("graveyard/lightpost-single", 0.75f, 0, 0.75f, 0, 0.32f);
    P("suburban/planter", 0, 0, -0.8f, 0, 0.7f);
    Prev("arena/statue");

    /* ============================ SERVICES =========================== */
    NewDef("townhall", "Town Hall", CAT_SERVICES, KIND_SERVICE, 2, 2, 3000, 10);
    Desc("The heart of your town. Raises the town rating and civic pride.");
    D->unique = true;
    D->jobs = 4;
    D->beauty = 3.0f;
    D->radius = 8;
    D->lightRadius = 2.5f;
    P("commercial/building-skyscraper-c", 0, 0, -0.3f, 0, 0.75f);
    P("arena/floor-detail", -0.5f, 0.0f, 0.6f, 0, 1.0f);
    P("arena/floor-detail", 0.5f, 0.0f, 0.6f, 0, 1.0f);
    P("arena/statue", -0.7f, 0, 0.7f, 0, 0.45f);
    P("pirate/flag-high", 0.75f, 0, 0.75f, 0, 0.25f);
    P("suburban/planter", 0.0f, 0, 0.75f, 0, 0.6f);
    Prev("commercial/building-skyscraper-c");

    NewDef("firestation", "Fire Station", CAT_SERVICES, KIND_SERVICE, 2, 2, 1800, 12);
    Desc("Sends a fire truck to put out fires within range. Citizens feel safer.");
    D->service = SERVICE_FIRE;
    D->radius = 14;
    D->jobs = 4;
    D->lightRadius = 1.8f;
    D->lightColor = (Color){255, 90, 60, 255};
    P("industrial/building-c", 0, 0, -0.45f, 0, 0.85f);
    P("cars/firetruck", -0.4f, 0, 0.5f, 0, 0.26f);
    P("roads/construction-light", 0.6f, 0, 0.7f, 0, 0.8f);
    Prev("cars/firetruck");

    NewDef("clinic", "Clinic", CAT_SERVICES, KIND_SERVICE, 2, 2, 2200, 14);
    Desc("Doctors heal sick citizens. Without one, illness can be fatal.");
    D->service = SERVICE_HEALTH;
    D->radius = 16;
    D->jobs = 5;
    D->capacity = 8;
    D->lightRadius = 1.8f;
    D->lightColor = (Color){200, 255, 255, 255};
    GAIN({NEED_COMFORT, 10});
    D->visitMinutes = 120;
    P("commercial/building-h", -0.35f, 0, -0.35f, 0, 0.8f);
    P("cars/ambulance", 0.45f, 0, 0.45f, 0, 0.26f);
    P("characters/aid-defibrillator-red", -0.6f, 0, 0.6f, 0, 0.6f);
    P("characters/wheelchair", -0.25f, 0, 0.65f, 30, 0.45f);
    Prev("cars/ambulance");

    NewDef("police", "Police Station", CAT_SERVICES, KIND_SERVICE, 2, 2, 2000, 12);
    Desc("Keeps raiders away from your shops at night. Citizens feel safer.");
    D->service = SERVICE_POLICE;
    D->radius = 14;
    D->jobs = 4;
    D->lightRadius = 1.8f;
    D->lightColor = (Color){120, 160, 255, 255};
    P("commercial/building-f", -0.4f, 0, -0.4f, 0, 0.8f);
    P("cars/police", 0.45f, 0, 0.4f, 0, 0.26f);
    P("roads/road-sign-stop", -0.7f, 0, 0.75f, 0, 0.7f);
    Prev("cars/police");

    NewDef("cemetery", "Cemetery", CAT_SERVICES, KIND_CEMETERY, 2, 2, 800, 3);
    Desc("A peaceful resting place. Without one, families grieve much longer.");
    D->capacity = 16;
    D->beauty = 0.5f;
    P("graveyard/stone-wall", -0.5f, 0, -0.95f, 0, 0.5f);
    P("graveyard/stone-wall", 0.5f, 0, -0.95f, 0, 0.5f);
    P("graveyard/gravestone-cross-large", -0.5f, 0, -0.5f, 0, 0.5f);
    P("graveyard/gravestone-round", 0.0f, 0, -0.5f, 0, 0.5f);
    P("graveyard/gravestone-wide", 0.5f, 0, -0.5f, 0, 0.5f);
    P("graveyard/pine", -0.8f, 0, 0.7f, 0, 0.45f);
    P("graveyard/bench", 0.4f, 0, 0.6f, 180, 0.5f);
    P("graveyard/urn-round", 0.8f, 0, 0.8f, 0, 0.5f);
    Prev("graveyard/gravestone-cross-large");

    /* ============================ PARKS & NATURE ===================== */
    struct {
        const char *id, *name, *desc;
        int cost;
        float beauty, scale;
        const char* vars[10];
    } nat[] = {
        {"tree",
         "Leafy Tree",
         "Shade and birdsong. Random species from all over.",
         25,
         1.0f,
         0.5f,
         {"suburban/tree-large", "suburban/tree-small", "coaster/tree", "coaster/tree-large",
          "forest/tree", "forest/tree-high", "platformer/tree", NULL}},
        {"pine",
         "Pine Tree",
         "Evergreen and fragrant.",
         25,
         0.9f,
         0.45f,
         {"graveyard/pine", "platformer/tree-pine", "platformer/tree-pine-small",
          "graveyard/pine-crooked", NULL}},
        {"palm",
         "Palm Tree",
         "Instant holiday vibes.",
         35,
         1.2f,
         0.25f,
         {"pirate/palm-straight", "pirate/palm-bend", "pirate/palm-detailed-straight",
          "pirate/palm-detailed-bend", NULL}},
        {"flowers",
         "Flower Bed",
         "Colourful blooms. Nature lovers stop to smell them.",
         15,
         1.2f,
         0.55f,
         {"coaster/flowers", "platformer/flowers", "platformer/flowers-tall", "platformer/plant",
          "forest/plant", NULL}},
        {"hedge", "Hedge", "Neatly trimmed greenery.", 15, 0.6f, 0.5f, {"platformer/hedge", NULL}},
        {"rocks",
         "Boulders",
         "Natural rocks for a rugged look.",
         10,
         0.4f,
         0.4f,
         {"pirate/rocks-a", "pirate/rocks-b", "pirate/rocks-c", "holiday/rocks-large",
          "forest/rocks-high", "graveyard/rocks", NULL}},
        {"mushrooms",
         "Mushroom Patch",
         "Quirky fungi. Spooky fans approve.",
         10,
         0.5f,
         0.6f,
         {"platformer/mushrooms", NULL}},
        {"planter",
         "Planter",
         "Potted plants for the sidewalk.",
         20,
         0.8f,
         0.7f,
         {"suburban/planter", NULL}},
        {"bench",
         "Bench",
         "Somewhere to sit and people-watch.",
         20,
         0.4f,
         0.5f,
         {"coaster/bench", "skate/bench", "holiday/bench", "graveyard/bench", NULL}},
        {"trash",
         "Trash Bin",
         "Keeps nearby streets free of litter.",
         30,
         0.2f,
         0.5f,
         {"coaster/trash", "roads/dumpster", NULL}},
        {"fence",
         "Picket Fence",
         "Good fences make good neighbours.",
         8,
         0.2f,
         0.7f,
         {"suburban/fence", "suburban/fence-low", NULL}},
        {"lamp",
         "Lamp Post",
         "Lights up the night. Makes streets feel safe.",
         40,
         0.3f,
         0.35f,
         {"graveyard/lightpost-single", "graveyard/lightpost-double", "roads/light-square",
          "roads/light-curved", NULL}},
        {"flag",
         "Flag Pole",
         "Show your colours.",
         30,
         0.6f,
         0.3f,
         {"pirate/flag-high", "pirate/flag-high-pennant", "forest/flag", NULL}},
    };

    for (size_t i = 0; i < sizeof(nat) / sizeof(nat[0]); i++) {
        NewDef(nat[i].id, nat[i].name, CAT_PARKS, KIND_DECOR, 1, 1, nat[i].cost, 0);
        Desc(nat[i].desc);
        D->beauty = nat[i].beauty;
        D->scale = nat[i].scale;
        D->radius = 2;

        for (int v = 0; v < 10 && nat[i].vars[v]; v++) {
            Var(nat[i].vars[v]);
        }

        Prev(nat[i].vars[0]);

        if (strcmp(nat[i].id, "lamp") == 0) {
            D->lightRadius = 2.6f;
            D->tags = 0;
        }

        if (strcmp(nat[i].id, "tree") == 0 || strcmp(nat[i].id, "pine") == 0) {
            D->winterModel = "holiday/tree-snow-a";
        }
    }

    /* ============================ SEASONAL =========================== */
    struct {
        const char *id, *name, *model;
        int cost;
        float beauty, scale;
        float light;
    } fest[] = {
        {"xmastree", "Festive Tree", "holiday/tree-decorated", 180, 3.0f, 0.36f, 2.2f},
        {"snowman", "Snowman", "holiday/snowman-hat", 60, 1.5f, 0.4f, 0},
        {"presents", "Present Pile", "holiday/present-a-rectangle", 40, 1.0f, 0.45f, 0},
        {"reindeer", "Reindeer & Sled", "holiday/reindeer", 120, 1.8f, 0.4f, 0},
        {"sled", "Sled", "holiday/sled-long", 30, 0.6f, 0.4f, 0},
        {"nutcracker", "Nutcracker", "holiday/nutcracker", 80, 1.2f, 0.4f, 0},
        {"menorah", "Menorah", "holiday/hanukkah-menorah-candles", 80, 1.5f, 0.45f, 1.4f},
        {"kinara", "Kinara", "holiday/kwanzaa-kinara", 80, 1.5f, 0.45f, 1.4f},
        {"dreidel", "Giant Dreidel", "holiday/hanukkah-dreidel", 50, 1.0f, 0.5f, 0},
        {"festivus", "Festivus Pole", "holiday/festivus-pole", 20, 0.3f, 0.4f, 0},
        {"candycane", "Candy Cane", "holiday/candy-cane-red", 25, 0.8f, 0.45f, 0},
        {"gingerbread", "Gingerbread Pal", "holiday/gingerbread-man", 40, 1.0f, 0.45f, 0},
        {"wreath", "Wreath Stand", "holiday/wreath-decorated", 40, 1.0f, 0.45f, 0},
        {"hlantern", "Holiday Lantern", "holiday/lantern", 45, 0.8f, 0.45f, 1.8f},
        {"pumpkin", "Jack-o'-Lantern", "graveyard/pumpkin-carved", 30, 1.0f, 0.5f, 1.2f},
        {"snowpile", "Snow Pile", "holiday/snow-pile", 10, 0.4f, 0.5f, 0},
    };

    for (size_t i = 0; i < sizeof(fest) / sizeof(fest[0]); i++) {
        NewDef(fest[i].id, fest[i].name, CAT_SEASONAL, KIND_DECOR, 1, 1, fest[i].cost, 0);
        Desc(
            "Festive decoration. Gives a much bigger beauty bonus during its "
            "season.");
        D->beauty = fest[i].beauty;
        D->scale = fest[i].scale;
        D->tags = TAG_FESTIVE;
        D->radius = 3;
        D->lightRadius = fest[i].light;
        Var(fest[i].model);
        Prev(fest[i].model);

        if (strcmp(fest[i].id, "reindeer") == 0) {
            D->variantCount = 0;
            P("holiday/reindeer", 0, 0, -0.15f, 90, 0.35f);
            P("holiday/sled", 0, 0, 0.25f, 90, 0.35f);
        }

        if (strcmp(fest[i].id, "pumpkin") == 0) {
            D->lightColor = (Color){255, 140, 40, 255};
            Var("graveyard/pumpkin-tall-carved");
        }
    }

    /* Resolve every model name to an id */
    for (int i = 0; i < DEF_COUNT; i++) {
        BuildingDef* d = &DEFS[i];

        for (int v = 0; v < d->variantCount; v++) {
            d->variantIds[v] = ModelFind(d->variants[v]);
        }

        for (int p = 0; p < d->partCount; p++) {
            d->parts[p].mid = ModelFind(d->parts[p].model);
        }

        for (int r = 0; r < 4; r++) {
            d->rideModelIds[r] = d->rideModels[r] ? ModelFind(d->rideModels[r]) : -1;
        }
    }
}

int DefFind(const char* id) {
    for (int i = 0; i < DEF_COUNT; i++) {
        if (strcmp(DEFS[i].id, id) == 0) {
            return i;
        }
    }

    return -1;
}

/* Any raw model from any pack can be placed as a 1x1 decoration */
int DefCatalog(const char* modelPath) {
    int f = DefFind(modelPath);

    if (f >= 0) {
        return f;
    }

    if (DEF_COUNT >= MAX_DEFS) {
        return -1;
    }

    const char* id = Dup(modelPath);
    const char* slash = strchr(id, '/');
    char* nice = strdup(slash ? slash + 1 : id);

    for (char* c = nice; *c; c++) {
        if (*c == '-' || *c == '_') {
            *c = ' ';
        }
    }

    if (nice[0] >= 'a' && nice[0] <= 'z') {
        nice[0] -= 32;
    }

    NewDef(id, nice, CAT_CATALOG, KIND_DECOR, 1, 1, 10, 0);
    Desc(
        "Decoration from the asset catalog. Every model from every pack can be "
        "placed!");
    D->beauty = 0.3f;
    D->radius = 1;
    Var(id);
    Prev(id);
    D->variantIds[0] = ModelFind(id);

    /* auto-fit scale so it fits roughly on one tile */
    ModelEntry* e = ModelGet(D->variantIds[0]);

    if (e) {
        Vector3 sz = Vector3Subtract(e->bounds.max, e->bounds.min);
        float m = fmaxf(sz.x, sz.z);
        D->scale = m > 0.01f ? fminf(1.0f, 0.95f / m) : 1.0f;

        if (strncmp(id, "characters/", 11) == 0 || strstr(id, "character-")) {
            D->scale = 0.45f;
        }

        if (strncmp(id, "cars/", 5) == 0) {
            D->scale = fminf(D->scale, 0.3f);
        }

        if (strncmp(id, "pets/", 5) == 0) {
            D->scale = 0.14f;
        }
    }

    return DEF_COUNT - 1;
}

const char* NeedName(NeedType n) {
    static const char* names[] = {"Hunger",  "Energy",   "Fun",    "Social",
                                  "Hygiene", "Shopping", "Comfort"};
    return names[n];
}

const char* TraitName(int t) {
    static const char* names[] = {"Thrill Seeker", "Foodie",     "Nature Lover", "Social Butterfly",
                                  "Loner",         "Workaholic", "Lazy",         "Night Owl",
                                  "Animal Lover",  "Spooky",     "Geek",         "Frugal",
                                  "Neat Freak",    "Athletic",   "Shopaholic"};
    return (t >= 0 && t < TRAIT_COUNT) ? names[t] : "?";
}

const char* TraitDesc(int t) {
    static const char* d[] = {"Craves rides and gets bored fast.",
                              "Gets hungry quickly, loves restaurants.",
                              "Happier near trees and flowers, hates pollution.",
                              "Needs company all the time.",
                              "Happy alone, dislikes crowds.",
                              "Loves going to work.",
                              "Tires quickly and sleeps in.",
                              "Stays out late, sleeps late.",
                              "Wants a pet. Loves the petting zoo.",
                              "Adores graveyards and ghosts.",
                              "Arcades, museums and robots!",
                              "Hates high prices.",
                              "Hates litter and pollution.",
                              "Skate parks, arenas and karts.",
                              "Can't stop shopping."};
    return (t >= 0 && t < TRAIT_COUNT) ? d[t] : "";
}

const char* CategoryName(BuildCategory c) {
    static const char* n[] = {"Roads", "Housing",  "Shops",    "Industry", "Fun",
                              "Parks", "Services", "Seasonal", "Catalog"};
    return n[c];
}
