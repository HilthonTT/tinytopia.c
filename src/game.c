/*
 * Game state lifecycle: new game, demo town, per-frame update & draw.
 */
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Game G;

static void ClearArea(int x, int z, int w, int h);

/* starter buildings: clear any generated trees/rocks in the footprint first so
 * the placement doesn't fail (or overlap) */
static int PlaceStarter(const char* id, int x, int z, int rot) {
    int def = DefFind(id);

    if (def < 0) {
        return -1;
    }

    int w, h;
    FootprintSize(def, rot, &w, &h);

    for (int i = 0; i < w; i++) {
        for (int k = 0; k < h; k++) {
            int b = BuildingAt(x + i, z + k);

            if (b >= 0 && DEFS[G.buildings[b].def].kind != KIND_DECOR) {
                return -1;
            }
        }
    }

    ClearArea(x, z, w, h);
    return PlaceBuilding(def, x, z, rot, true);
}

void GameNew(const char* townName, const char* flag, unsigned seed) {
    Settings keep = G.settings;
    char titleName[32];
    memcpy(titleName, G.titleName, sizeof titleName);
    UiState ui = G.ui;
    memset(&G.tiles, 0, sizeof(G.tiles));
    memset(G.buildings, 0, sizeof(G.buildings));
    memset(G.citizens, 0, sizeof(G.citizens));
    memset(G.vehicles, 0, sizeof(G.vehicles));
    memset(G.pets, 0, sizeof(G.pets));
    memset(G.fx, 0, sizeof(G.fx));
    memset(G.notes, 0, sizeof(G.notes));
    G.logCount = 0;
    G.buildingCount = 0;
    CitizensResetClock();
    G.settings = keep;
    memcpy(G.titleName, titleName, sizeof titleName);
    memset(&G.ui, 0, sizeof(G.ui));
    G.ui.selectedBuilding = G.ui.selectedCitizen = -1;
    G.ui.buildDef = -1;
    G.ui.tab = CAT_HOUSING;
    (void)ui;
    EconomyInit();
    RequestsReset();
    G.policies = 0;
    memset(&G.housing, 0, sizeof(G.housing));
    snprintf(G.eco.townName, sizeof(G.eco.townName), "%s",
             townName && townName[0] ? townName : "Tinytopia");
    snprintf(G.eco.flag, sizeof(G.eco.flag), "%s", flag ? flag : "BE");
    G.season = SEASON_SPRING;
    CameraInit();
    WorldGenerate(seed);
    SeedRand(seed ^ 0xA5A5u);

    /* starter town */
    PlaceStarter("townhall", 27, 27, 3);
    int h1 = PlaceStarter("house", 21, 31, 2);
    int h2 = PlaceStarter("house", 22, 31, 2);
    int h3 = PlaceStarter("house", 23, 31, 2);
    PlaceStarter("foodstall", 24, 31, 2);
    PlaceStarter("park", 24, 29, 0);
    PlaceStarter("toilets", 25, 31, 2);
    PlaceStarter("shop", 22, 29, 0);
    PlaceStarter("playground", 20, 28, 0);
    RecomputeEntrances();
    int homes[3] = {h1, h2, h3};

    for (int i = 0; i < 7; i++) {
        if (homes[i % 3] >= 0) {
            CitizenSpawn(homes[i % 3], false);
        }
    }

    LogEvent("%s was founded!", G.eco.townName);
    Notify(
        TextFormat("Welcome to %s! Build homes, shops and fun to grow your town.", G.eco.townName),
        EMO_STAR, GOLD, -1, -1);
    G.screen = SCREEN_GAME;
}

/* ---------------- demo town ---------------- */
static bool FreeArea(int x, int z, int w, int h, bool water) {
    for (int i = 0; i < w; i++) {
        for (int k = 0; k < h; k++) {
            Tile* t = TileAt(x + i, z + k);

            if (!t || t->way || (t->terrain == TERRAIN_WATER && !water)) {
                return false;
            }

            if (t->building >= 0 && DEFS[G.buildings[t->building].def].kind != KIND_DECOR) {
                return false;
            }
        }
    }

    return true;
}

static void ClearArea(int x, int z, int w, int h) {
    for (int i = 0; i < w; i++) {
        for (int k = 0; k < h; k++) {
            int b = BuildingAt(x + i, z + k);

            if (b >= 0) {
                RemoveBuilding(b, false);
            }
        }
    }
}

static bool FrontHasWay(int def, int x, int z, int rot) {
    int w, h;
    FootprintSize(def, rot, &w, &h);
    static const int dx[4] = {0, 1, 0, -1}, dz[4] = {1, 0, -1, 0};
    int len = (rot & 1) ? h : w;

    for (int i = 0; i < len; i++) {
        int tx, tz;

        if (dx[rot] == 0) {
            tx = x + i;
            tz = dz[rot] > 0 ? z + h : z - 1;
        } else {
            tz = z + i;
            tx = dx[rot] > 0 ? x + w : x - 1;
        }

        if (IsWalkable(tx, tz)) {
            return true;
        }
    }

    return false;
}

/* place near (x,z) (top-left), preferring a rotation whose front touches a road
 */
static int Demo(const char* id, int x, int z) {
    int def = DefFind(id);

    if (def < 0) {
        return -1;
    }

    bool decor = DEFS[def].kind == KIND_DECOR;

    for (int r = 0; r <= 2; r++) {
        for (int ox = -r; ox <= r; ox++) {
            for (int oz = -r; oz <= r; oz++) {
                if (abs(ox) != r && abs(oz) != r) {
                    continue;
                }

                for (int pass = 0; pass < 2; pass++) {
                    for (int rot = 0; rot < 4; rot++) {
                        int w, h;
                        FootprintSize(def, rot, &w, &h);
                        int px = x + ox, pz = z + oz;

                        if (!FreeArea(px, pz, w, h, DEFS[def].waterOk)) {
                            continue;
                        }

                        if (pass == 0 && !decor && !FrontHasWay(def, px, pz, rot)) {
                            continue;
                        }

                        if (pass == 1 && !decor) {
                            continue;
                        }

                        ClearArea(px, pz, w, h);
                        return PlaceBuilding(def, px, pz, decor ? RandInt(0, 3) : rot, true);
                    }
                }
            }
        }
    }

    return -1;
}

static void DemoRoad(int x0, int z0, int x1, int z1, WayType w) {
    for (int x = x0; x <= x1; x++) {
        for (int z = z0; z <= z1; z++) {
            Tile* t = TileAt(x, z);

            if (!t || t->terrain == TERRAIN_WATER) {
                continue;
            }

            int b = t->building;

            if (b >= 0) {
                RemoveBuilding(b, false);
            }

            WorldSetWay(x, z, w);
        }
    }
}

void GameBuildDemo(void) {
    /* road grid */
    DemoRoad(18, 22, 34, 22, WAY_ROAD);
    DemoRoad(18, 40, 34, 40, WAY_ROAD);
    DemoRoad(18, 22, 18, 40, WAY_ROAD);
    DemoRoad(34, 14, 34, 40, WAY_ROAD);
    DemoRoad(26, 14, 26, 22, WAY_ROAD);
    DemoRoad(10, 26, 10, 34, WAY_ROAD);
    DemoRoad(23, 23, 23, 29, WAY_PATH);
    DemoRoad(30, 36, 33, 36, WAY_PATH);
    WorldUpdateWayMasks();
    RecomputeEntrances();

    /* block A: homes, a path through a little park */
    for (int x = 19; x <= 22; x++) {
        Demo("house", x, 23);
    }

    for (int x = 24; x <= 25; x++) {
        Demo("house", x, 23);
    }

    Demo("toytrain", 19, 28);
    Demo("market", 21, 28);
    Demo("plaza", 24, 25);
    Demo("xmastree", 20, 25);
    Demo("snowman", 21, 26);
    Demo("presents", 19, 25);
    Demo("reindeer", 22, 25);
    Demo("flowers", 19, 26);
    Demo("tree", 20, 26);
    Demo("lamp", 22, 27);
    Demo("bench", 24, 27);

    /* block B: commerce around the town hall */
    Demo("shop", 29, 29);
    Demo("restaurant", 30, 29);
    Demo("drinks", 31, 29);
    Demo("shop", 32, 29);
    Demo("info", 33, 29);

    for (int x = 28; x <= 33; x++) {
        Demo(x % 2 ? "apartments" : "shop", x, 23);
    }

    Demo("trash", 29, 28);
    Demo("trash", 32, 28);
    Demo("tree", 30, 25);
    Demo("tree", 32, 26);
    Demo("flowers", 31, 26);
    Demo("palm", 33, 25);

    /* block C: entertainment & homes */
    Demo("arcade", 19, 31);
    Demo("dungeon", 21, 31);
    Demo("petshop", 25, 33);

    for (int x = 19; x <= 25; x++) {
        Demo("house", x, 35);
    }

    Demo("tree", 20, 33);
    Demo("flowers", 22, 33);
    Demo("bench", 23, 33);

    /* block D: theme park */
    Demo("coaster_steel", 27, 31);
    Demo("karts", 31, 31);
    Demo("skatepark", 27, 36);
    Demo("haunted", 31, 37);
    Demo("foodstall", 30, 35);
    Demo("toilets", 33, 35);
    Demo("drinks", 31, 35);

    /* block E: services */
    Demo("clinic", 19, 37);
    Demo("firestation", 21, 37);
    Demo("police", 23, 37);
    Demo("cemetery", 25, 38);

    /* north: industry & energy */
    Demo("factory", 19, 20);
    Demo("factory", 21, 20);
    Demo("robotics", 23, 20);
    Demo("shipyard", 27, 20);
    Demo("solar", 29, 20);
    Demo("windmill", 31, 21);
    Demo("windmill", 32, 21);
    Demo("watertower", 33, 21);
    Demo("mine", 27, 16);

    /* west: nature & beach life */
    Demo("campsite", 12, 28);
    Demo("treehouse", 15, 29);
    Demo("treehouse", 16, 29);
    Demo("treehouse", 11, 27);
    Demo("shack", 14, 31);
    Demo("shack", 15, 31);
    Demo("shack", 11, 33);
    Demo("petzoo", 11, 31);
    Demo("park", 17, 29);
    Demo("foodstall", 16, 31);

    /* east: big attractions */
    Demo("arena", 35, 25);
    Demo("spacemuseum", 35, 29);
    Demo("cavetour", 35, 33);
    Demo("pirateship", 35, 37);
    Demo("coaster_flume", 36, 14);
    Demo("coaster_wood", 29, 13);
    Demo("habitat", 35, 21);

    RecomputeEntrances();
    WorldUpdateFields();

    /* residents */
    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive || DEFS[b->def].kind != KIND_HOME) {
            continue;
        }

        int n = (int)ceilf(DEFS[b->def].capacity * 0.6f);

        if (n > 8) {
            n = 8;
        }

        for (int k = 0; k < n; k++) {
            int c = CitizenSpawn(i, false);

            if (c >= 0 && RandF() < 0.12f) {
                G.citizens[c].pet = PetSpawn(c, i, BuildingDoor(b));
            }
        }
    }

    CitizensHourly();
    G.eco.money = 80000;
    G.eco.minuteOfDay = 9 * 60;
    Notify("Demo town loaded - explore, inspect citizens and keep building!", EMO_STARS, GOLD, -1,
           -1);
}

/* ---------------- frame ---------------- */
void GameUpdate(float dt) {
    G.time += dt;

    if (IsKeyPressed(KEY_SPACE)) {
        G.eco.speed = G.eco.speed == 0 ? 1 : 0;
    }

    if (IsKeyPressed(KEY_ONE)) {
        G.eco.speed = 1;
    }

    if (IsKeyPressed(KEY_TWO)) {
        G.eco.speed = 2;
    }

    if (IsKeyPressed(KEY_THREE)) {
        G.eco.speed = 3;
    }

    if (IsKeyPressed(KEY_F2)) {
        G.settings.shadows = !G.settings.shadows;
    }

    if (IsKeyPressed(KEY_F3)) {
        G.settings.postfx = !G.settings.postfx;
    }

    if (IsKeyPressed(KEY_F5)) {
        if (SaveGame("tinytopia.sav")) {
            Notify("Game saved.", EMO_STAR, LIME, -1, -1);
        } else {
            Notify("Could not save the game!", EMO_EXCLAIM, RED, -1, -1);
        }
    }

    if (IsKeyPressed(KEY_F9)) {
        if (LoadGame("tinytopia.sav")) {
            Notify("Game loaded.", EMO_STAR, LIME, -1, -1);
        } else {
            Notify("No save found.", EMO_QUESTION, ORANGE, -1, -1);
        }
    }

    float speedMul =
        G.eco.speed == 0 ? 0 : (G.eco.speed == 1 ? 1.0f : (G.eco.speed == 2 ? 2.0f : 4.0f));
    float dtMin = dt * 4.0f * speedMul; /* 1 real second = 4 game minutes at 1x */
    if (dtMin > 10) {
        dtMin = 10;
    }

    UiUpdate();
    CameraUpdate(dt);
    BuildUpdate();
    EconomyUpdate(dtMin);
    CitizensUpdate(dtMin, dt);
    VehiclesUpdate(dtMin, dt);
    PetsUpdate(dtMin, dt);
    FxUpdate(dt * (speedMul > 0 ? 1 : 0.3f));

    /* smoke from burning buildings & factory chimneys */
    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        if (b->onFire > 0 && RandF() < 0.3f) {
            FxSpawn(FX_SMOKE,
                    Vector3Add(BuildingCenter(b),
                               (Vector3){RandRange(-0.3f, 0.3f), 0.8f, RandRange(-0.3f, 0.3f)}),
                    (Vector3){0, 0.8f, 0}, 2.5f, 0.12f, (Color){60, 60, 60, 255});
        } else if (DEFS[b->def].pollution > 1.5f && b->workers > 0 && RandF() < 0.03f * speedMul) {
            FxSpawn(FX_SMOKE,
                    Vector3Add(BuildingCenter(b),
                               (Vector3){RandRange(-0.3f, 0.3f), 1.3f, RandRange(-0.3f, 0.3f)}),
                    (Vector3){0.1f, 0.5f, 0}, 3.0f, 0.1f, (Color){150, 150, 150, 255});
        }
    }
}

void GameDraw(void) {
    RenderWorld();

    if (!G.settings.hideUi) {
        UiDraw();
    }
}
