/*
 * Traffic, service vehicles and pets.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"

static const char* s_carModels[] = {
    "cars/sedan",
    "cars/taxi",
    "cars/suv",
    "cars/van",
    "cars/hatchback-sports",
    "cars/delivery",
    "cars/truck",
    "cars/sedan-sports",
    "cars/suv-luxury",
    "cars/delivery-flat",
    "cars/truck-flat",
    "cars/garbage-truck",
    "cars/police",
    "cars/race",
    "cars/tractor",
    "cars/race-future",
    /* service vehicles: never picked for random traffic */
    "cars/firetruck",
    "cars/ambulance",
};
#define CAR_MODELS     ((int)(sizeof(s_carModels) / sizeof(s_carModels[0])))
#define TRAFFIC_MODELS 16
static int s_carIds[CAR_MODELS];
static bool s_ready;

static const char* s_petModels[] = {
    "pets/animal-beaver",      "pets/animal-bee",     "pets/animal-bunny",    "pets/animal-cat",
    "pets/animal-caterpillar", "pets/animal-chick",   "pets/animal-cow",      "pets/animal-crab",
    "pets/animal-deer",        "pets/animal-dog",     "pets/animal-elephant", "pets/animal-fish",
    "pets/animal-fox",         "pets/animal-giraffe", "pets/animal-hog",      "pets/animal-koala",
    "pets/animal-lion",        "pets/animal-monkey",  "pets/animal-panda",    "pets/animal-parrot",
    "pets/animal-penguin",     "pets/animal-pig",     "pets/animal-polar",    "pets/animal-tiger",
};
#define PET_MODELS ((int)(sizeof(s_petModels) / sizeof(s_petModels[0])))
static int s_petIds[PET_MODELS];

static void Ensure(void) {
    if (s_ready) {
        return;
    }

    for (int i = 0; i < CAR_MODELS; i++) {
        s_carIds[i] = ModelFind(s_carModels[i]);
    }

    for (int i = 0; i < PET_MODELS; i++) {
        s_petIds[i] = ModelFind(s_petModels[i]);
    }

    s_ready = true;
}

static int s_roadTiles[MAP_W * MAP_H];
static int s_roadCount;

static void CollectRoads(void) {
    s_roadCount = 0;

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            if (G.tiles[x][z].way == WAY_ROAD) {
                s_roadTiles[s_roadCount++] = x + z * MAP_W;
            }
        }
    }
}

static bool RouteVehicle(Vehicle* v, int sx, int sz, int tx, int tz) {
    v->pathLen = FindPath(sx, sz, tx, tz, v->path, MAX_PATH, true);
    v->pathPos = 0;
    return v->pathLen > 1;
}

static int SpawnCar(void) {
    if (s_roadCount < 4) {
        return -1;
    }

    for (int i = 0; i < MAX_VEHICLES; i++) {
        Vehicle* v = &G.vehicles[i];

        if (v->alive) {
            continue;
        }

        memset(v, 0, sizeof(*v));
        int a = s_roadTiles[RandInt(0, s_roadCount - 1)];
        int b = s_roadTiles[RandInt(0, s_roadCount - 1)];

        if (!RouteVehicle(v, a % MAP_W, a / MAP_W, b % MAP_W, b / MAP_W)) {
            return -1;
        }

        v->alive = true;
        int r = RandInt(0, 100);
        v->model =
            r < 60 ? RandInt(0, 4) : (r < 95 ? RandInt(5, 11) : RandInt(12, TRAFFIC_MODELS - 1));
        v->speed = RandRange(1.6f, 2.3f);
        v->pos = TileCenter(a % MAP_W, a / MAP_W);
        v->targetBuilding = -1;
        return i;
    }

    return -1;
}

int VehicleDispatch(const char* model, int building) {
    Ensure();

    if (!model || building < 0 || building >= G.buildingCount || !G.buildings[building].alive) {
        return -1;
    }

    Building* target = &G.buildings[building];
    ServiceType st = strstr(model, "fire")
                         ? SERVICE_FIRE
                         : (strstr(model, "ambulance") ? SERVICE_HEALTH : SERVICE_POLICE);
    int from = -1;
    float bd = 1e9f;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive || DEFS[b->def].service != st || b->entX < 0) {
            continue;
        }

        float d = Vector3Distance(BuildingCenter(b), BuildingCenter(target));

        if (d < bd && d <= DEFS[b->def].radius + 2) {
            bd = d;
            from = i;
        }
    }

    if (from < 0 || target->entX < 0) {
        return -1;
    }

    Building* fb = &G.buildings[from];

    /* find drivable tiles next to both entrances */
    int sx = fb->entX, sz = fb->entZ, tx = target->entX, tz = target->entZ;

    if (!IsDrivable(sx, sz) || !IsDrivable(tx, tz)) {
        return -1;
    }

    for (int i = 0; i < MAX_VEHICLES; i++) {
        Vehicle* v = &G.vehicles[i];

        if (v->alive) {
            continue;
        }

        memset(v, 0, sizeof(*v));

        if (!RouteVehicle(v, sx, sz, tx, tz)) {
            return -1;
        }

        v->alive = true;
        v->service = true;
        v->model = -1;

        for (int m = 0; m < CAR_MODELS; m++) {
            if (strcmp(s_carModels[m], model) == 0) {
                v->model = m;
            }
        }

        if (v->model < 0) {
            v->model = 0;
            s_carIds[0] = ModelFind("cars/sedan");
        }

        v->speed = 3.2f;
        v->pos = TileCenter(sx, sz);
        v->targetBuilding = building;
        return i;
    }

    return -1;
}

static Vector3 LanePoint(const Vehicle* v, int i) {
    int code = v->path[i];
    Vector3 p = TileCenter(code % MAP_W, code / MAP_W);
    int j = i + 1 < v->pathLen ? i + 1 : i, k = i > 0 ? i - 1 : i;
    float dx = (float)(v->path[j] % MAP_W - v->path[k] % MAP_W),
          dz = (float)(v->path[j] / MAP_W - v->path[k] / MAP_W);
    float len = sqrtf(dx * dx + dz * dz);

    if (len > 0.01f) {
        dx /= len;
        dz /= len;
        p.x += -dz * 0.17f;
        p.z += dx * 0.17f;
    }

    return p;
}

void VehiclesUpdate(float dtMin, float dt) {
    Ensure();

    if (G.roadsDirty) {
        WorldUpdateWayMasks();
    }

    static float collectTimer = 0;
    collectTimer -= dt;

    if (collectTimer <= 0) {
        CollectRoads();
        collectTimer = 2.0f;
    }

    float speedMul =
        G.eco.speed == 0 ? 0 : (G.eco.speed == 1 ? 1.0f : (G.eco.speed == 2 ? 2.0f : 4.0f));
    float sdt = dt * speedMul;

    int alive = 0;

    for (int i = 0; i < MAX_VEHICLES; i++) {
        if (G.vehicles[i].alive && !G.vehicles[i].service) {
            alive++;
        }
    }

    float rush = (G.eco.minuteOfDay > 7 * 60 && G.eco.minuteOfDay < 10 * 60) ||
                         (G.eco.minuteOfDay > 16 * 60 && G.eco.minuteOfDay < 19 * 60)
                     ? 1.5f
                     : 1.0f;
    if (IsNight()) {
        rush = 0.4f;
    }

    int want = (int)fminf(MAX_VEHICLES - 10, (3 + G.eco.population / 5.0f) * rush);

    if (dtMin > 0 && alive < want && RandF() < 0.1f) {
        SpawnCar();
    }

    for (int i = 0; i < MAX_VEHICLES; i++) {
        Vehicle* v = &G.vehicles[i];

        if (!v->alive) {
            continue;
        }

        if (v->pathPos >= v->pathLen) {
            if (v->service) {
                Building* b = v->targetBuilding >= 0 && v->targetBuilding < G.buildingCount
                                  ? &G.buildings[v->targetBuilding]
                                  : NULL;
                if (b && b->alive && b->onFire > 0) {
                    b->onFire = 0;
                    Notify(TextFormat("Firefighters saved %s!", b->name), EMO_STAR, SKYBLUE,
                           v->targetBuilding, -1);
                    for (int k = 0; k < 10; k++) {
                        FxSpawn(
                            FX_SPARK,
                            Vector3Add(BuildingCenter(b), (Vector3){RandRange(-0.4f, 0.4f), 0.5f,
                                                                    RandRange(-0.4f, 0.4f)}),
                            (Vector3){0, 1.2f, 0}, 1.0f, 0.1f, SKYBLUE);
                    }
                }

                v->life += sdt;

                if (v->life > 4) {
                    v->alive = false;
                }
            } else {
                v->alive = false;
            }

            continue;
        }
        /* if a road tile on our path vanished, give up */
        int code = v->path[v->pathPos];

        if (!IsDrivable(code % MAP_W, code / MAP_W)) {
            v->alive = false;
            continue;
        }

        Vector3 goal = LanePoint(v, v->pathPos);
        Vector3 d = Vector3Subtract(goal, v->pos);
        float dist = Vector3Length(d);

        /* simple following distance */
        float spd = v->speed;
        Vector3 fwd = {sinf(v->yaw * DEG2RAD), 0, cosf(v->yaw * DEG2RAD)};
        bool blocked = false;

        for (int k = 0; k < MAX_VEHICLES && v->t < 1.5f; k++) {
            if (k == i || !G.vehicles[k].alive) {
                continue;
            }

            Vector3 o = Vector3Subtract(G.vehicles[k].pos, v->pos);
            float od = Vector3Length(o);

            /* only yield to cars ahead that travel roughly the same way */
            Vector3 ofwd = {sinf(G.vehicles[k].yaw * DEG2RAD), 0,
                            cosf(G.vehicles[k].yaw * DEG2RAD)};
            if (od < 0.7f && Vector3DotProduct(o, fwd) > 0.5f * od &&
                Vector3DotProduct(fwd, ofwd) > 0.3f) {
                spd *= od < 0.4f ? 0.0f : 0.4f;
                blocked = od < 0.4f;
                break;
            }
        }
        /* a car stuck for a while just squeezes through (avoids gridlock) */
        v->t = blocked ? v->t + sdt : fmaxf(0, v->t - sdt * 2);

        if (v->t >= 1.5f && !blocked) {
            v->t = 0;
        }

        if (v->service) {
            spd = v->speed;
        }

        float step = spd * sdt;

        if (dist > 0.001f) {
            v->yaw = AngleLerp(v->yaw, atan2f(d.x, d.z) * RAD2DEG, Clamp01(sdt * 8));
        }

        if (dist <= step || dist < 0.05f) {
            v->pos = goal;
            v->pathPos++;
        } else {
            v->pos = Vector3Add(v->pos, Vector3Scale(d, step / dist));
        }

        Tile* t = TileAt((int)v->pos.x, (int)v->pos.z);

        if (t) {
            t->traffic = fminf(5, t->traffic + sdt * 0.5f);
        }

        if (v->service && RandF() < 0.05f) {
            FxSpawn(FX_SPARK, Vector3Add(v->pos, (Vector3){0, 0.4f, 0}), (Vector3){0, 0.4f, 0},
                    0.4f, 0.06f, (RandF() < 0.5f) ? RED : BLUE);
        }
    }
}

void VehiclesDraw(bool shadowPass) {
    Ensure();

    for (int i = 0; i < MAX_VEHICLES; i++) {
        Vehicle* v = &G.vehicles[i];

        if (!v->alive) {
            continue;
        }

        if (Vector3Distance(v->pos, G.rig.target) > G.rig.dist * 1.6f + 12) {
            continue;
        }

        if (shadowPass && Vector3Distance(v->pos, G.rig.target) > 30) {
            continue;
        }

        DrawModelLit(s_carIds[v->model], v->pos, v->yaw, 0.24f, WHITE);
    }
}

/* ------------------------------------------------------------------ */
/* Pets                                                                 */
/* ------------------------------------------------------------------ */
int PetSpawn(int owner, int home, Vector3 pos) {
    Ensure();

    for (int i = 0; i < MAX_PETS; i++) {
        Pet* p = &G.pets[i];

        if (p->alive) {
            continue;
        }

        memset(p, 0, sizeof(*p));
        p->alive = true;
        p->owner = owner;
        p->home = owner >= 0 ? -1 : home;
        p->model = RandInt(0, PET_MODELS - 1);
        p->pos = pos;
        p->goal = pos;
        p->yaw = RandRange(0, 360);
        p->hop = RandF() * 6;
        return i;
    }

    return -1;
}

void PetsOnBuildingRemoved(int b) {
    for (int i = 0; i < MAX_PETS; i++) {
        if (G.pets[i].alive && G.pets[i].owner < 0 && G.pets[i].home == b) {
            G.pets[i].alive = false;
        }
    }
}

void PetsUpdate(float dtMin, float dt) {
    (void)dtMin;
    float speedMul =
        G.eco.speed == 0 ? 0 : (G.eco.speed == 1 ? 1.0f : (G.eco.speed == 2 ? 2.0f : 4.0f));
    float sdt = dt * speedMul;

    for (int i = 0; i < MAX_PETS; i++) {
        Pet* p = &G.pets[i];

        if (!p->alive) {
            continue;
        }

        p->timer -= sdt;
        bool visible = true;

        if (p->owner >= 0) {
            Citizen* c = &G.citizens[p->owner];

            if (!c->alive || c->pet != i) {
                p->alive = false;
                continue;
            }

            if (c->state == CS_WALKING || c->state == CS_IDLE || c->state == CS_ARRIVING) {
                Vector3 back = {-sinf(c->yaw * DEG2RAD) * 0.28f, 0,
                                -cosf(c->yaw * DEG2RAD) * 0.28f};
                p->goal = Vector3Add(c->pos, back);

                if (Vector3Distance(p->pos, p->goal) > 4) {
                    p->pos = p->goal;
                }
            } else if (c->home >= 0 && G.buildings[c->home].alive) {
                /* hang around the home's front yard */
                if (p->timer <= 0) {
                    Vector3 door = BuildingDoor(&G.buildings[c->home]);
                    Vector3 cen = BuildingCenter(&G.buildings[c->home]);
                    Vector3 mid = Vector3Lerp(door, cen, 0.35f);
                    p->goal = (Vector3){mid.x + RandRange(-0.3f, 0.3f), 0,
                                        mid.z + RandRange(-0.3f, 0.3f)};
                    p->timer = RandRange(2, 6);
                }

                if (Vector3Distance(p->pos, p->goal) > 6) {
                    p->pos = p->goal;
                }
            } else {
                visible = false;
            }
        } else if (p->home >= 0) {
            Building* b = &G.buildings[p->home];

            if (!b->alive) {
                p->alive = false;
                continue;
            }

            if (p->timer <= 0) {
                Vector3 c = BuildingCenter(b);
                p->goal = (Vector3){c.x + RandRange(-b->w * 0.32f, b->w * 0.32f), 0,
                                    c.z + RandRange(-b->h * 0.32f, b->h * 0.32f)};
                p->timer = RandRange(2, 7);
            }
        }

        (void)visible;
        Vector3 d = Vector3Subtract(p->goal, p->pos);
        float dist = Vector3Length(d);

        if (dist > 0.05f) {
            float step = fminf(dist, 1.2f * sdt);
            p->pos = Vector3Add(p->pos, Vector3Scale(d, step / dist));
            p->yaw = AngleLerp(p->yaw, atan2f(d.x, d.z) * RAD2DEG, Clamp01(sdt * 6));
            p->hop += sdt * 14;
        } else {
            p->hop = Approach(p->hop, ceilf(p->hop / PI) * PI, sdt * 6);
        }
    }
}

void PetsDraw(bool shadowPass) {
    Ensure();

    for (int i = 0; i < MAX_PETS; i++) {
        Pet* p = &G.pets[i];

        if (!p->alive) {
            continue;
        }

        if (p->owner >= 0) {
            Citizen* c = &G.citizens[p->owner];

            if (!c->alive) {
                continue;
            }

            if ((c->state == CS_HOME || c->state == CS_INSIDE) && c->home < 0) {
                continue;
            }
        }

        if (Vector3Distance(p->pos, G.rig.target) > G.rig.dist * 1.6f + 10) {
            continue;
        }

        if (shadowPass && Vector3Distance(p->pos, G.rig.target) > 25) {
            continue;
        }

        Vector3 pos = p->pos;
        pos.y = fabsf(sinf(p->hop)) * 0.06f;

        if (p->model < 0 || p->model >= PET_MODELS) {
            p->model = 0; /* e.g. from a bad save */
        }

        DrawModelLit(s_petIds[p->model], pos, p->yaw, 0.11f, WHITE);
    }
}
