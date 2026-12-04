/*
 * Time, money, seasons, events, milestones and notifications.
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "game.h"

static float s_coinFxTimer;

void EconomyInit(void) {
    Economy* e = &G.eco;
    memset(e, 0, sizeof(*e));
    e->money = 15000;
    e->minuteOfDay = 7 * 60;
    e->speed = 1;
    e->taxRate = 0.10f;
    e->priceLevel = 1.0f;
    e->rating = 50;
    e->nextCitizenId = 1;
    e->dayIndex = 0;
}

bool IsNight(void) {
    return G.eco.minuteOfDay < 6 * 60 || G.eco.minuteOfDay > 20.5f * 60;
}

float DaylightFactor(void) {
    float h = G.eco.minuteOfDay / 60.0f;

    if (h < 6 || h > 20.5f) {
        return 0;
    }

    if (h < 7.5f) {
        return (h - 6) / 1.5f;
    }

    if (h > 19) {
        return (20.5f - h) / 1.5f;
    }

    return 1;
}

const char* SeasonName(Season s) {
    static const char* n[] = {"Spring", "Summer", "Autumn", "Winter"};
    return ((int)s >= 0 && (int)s < 4) ? n[s] : "?";
}

void Notify(const char* text, int icon, Color c, int building, int citizen) {
    for (int i = MAX_NOTES - 1; i > 0; i--) {
        G.notes[i] = G.notes[i - 1];
    }

    Note* n = &G.notes[0];
    snprintf(n->text, sizeof(n->text), "%s", text);
    n->timer = 8.0f;
    n->icon = icon;
    n->color = c;
    n->focusBuilding = building;
    n->focusCitizen = citizen;
    PlaySfx(SFX_ALERT);
}

void LogEvent(const char* fmt, ...) {
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (G.logCount >= MAX_LOG) {
        memmove(G.log[0], G.log[1], sizeof(G.log[0]) * (MAX_LOG - 1));
        G.logCount = MAX_LOG - 1;
    }

    int h = (int)(G.eco.minuteOfDay / 60), m = (int)fmodf(G.eco.minuteOfDay, 60);
    snprintf(G.log[G.logCount++], 128, "D%d %02d:%02d  %s", G.eco.dayIndex + 1, h, m, buf);
}

void Earn(float amount, Vector3 at, bool fx) {
    G.eco.money += amount;
    G.eco.incomeToday += amount;

    if (fx && s_coinFxTimer <= 0 && Vector3Distance(at, G.rig.target) < G.rig.dist * 1.2f + 6) {
        FxSpawn(FX_COIN, Vector3Add(at, (Vector3){0, 0.6f, 0}), (Vector3){0, 0.9f, 0}, 1.2f, 0.18f,
                GOLD);
        FxText(Vector3Add(at, (Vector3){0, 0.9f, 0}), TextFormat("+%s", FmtMoney(amount)),
               (Color){255, 220, 80, 255});
        PlaySfxAt(SFX_CASH, at);
        s_coinFxTimer = 0.25f;
    }
}

bool Spend(float amount) {
    if (G.eco.money < amount) {
        return false;
    }

    G.eco.money -= amount;
    G.eco.expensesToday += amount;
    return true;
}

/* ------------------------------------------------------------------ */
/* Policies                                                             */
/* ------------------------------------------------------------------ */
static const struct {
    const char *name, *desc;
    float base, perCitizen; /* daily cost */
} s_policies[POLICY_COUNT] = {
    {"Street Sweepers",
     "Crews clean the streets every night. Litter fades fast and less is dropped.", 40, 1.0f},
    {"Neighbourhood Watch",
     "Residents keep an eye out. Raiders show up far less often and are caught more easily.", 30,
     0.8f},
    {"Tourism Campaign", "Adverts in the big city. Twice as many tourists visit your attractions.",
     150, 0.5f},
    {"Community Festivals", "Weekly fairs and concerts. Every resident is a little happier.", 20,
     3.0f},
    {"Clean Air Act",
     "Strict filters on industry. Factories pollute half as much but export 25% less.", 60, 0.0f},
};

bool PolicyOn(PolicyId p) {
    return (G.policies >> p) & 1u;
}

const char* PolicyName(PolicyId p) {
    return s_policies[p].name;
}

const char* PolicyDesc(PolicyId p) {
    return s_policies[p].desc;
}

float PolicyCost(PolicyId p) {
    return s_policies[p].base + s_policies[p].perCitizen * G.eco.population;
}

float PoliciesDailyCost(void) {
    float sum = 0;

    for (int p = 0; p < POLICY_COUNT; p++) {
        if (PolicyOn((PolicyId)p)) {
            sum += PolicyCost((PolicyId)p);
        }
    }

    return sum;
}

/* ------------------------------------------------------------------ */
/* Ranks & medals                                                       */
/* ------------------------------------------------------------------ */
int TownRank(void) {
    int p = G.eco.population;

    if (p >= 300) {
        return 5;
    }

    if (p >= 150) {
        return 4;
    }

    if (p >= 75) {
        return 3;
    }

    if (p >= 30) {
        return 2;
    }

    if (p >= 10) {
        return 1;
    }

    return 0;
}

const char* RankName(int r) {
    static const char* n[] = {"Hamlet", "Village", "Town", "City", "Metropolis", "Megalopolis"};
    return n[r < 0 ? 0 : (r > 5 ? 5 : r)];
}

static const struct {
    const char *name, *desc;
} s_medals[9] = {
    {"First Neighbours", "Reach 10 citizens"},
    {"Growing Village", "Reach 30 citizens"},
    {"Proper Town", "Reach 75 citizens"},
    {"Big City", "Reach 150 citizens"},
    {"Metropolis", "Reach 300 citizens"},
    {"Happy Place", "80% happiness with 20+ citizens"},
    {"Tycoon", "Have $100k in the bank"},
    {"Thrill Capital", "Run 5 thrill attractions"},
    {"Green Town", "60 trees and 3 clean energy sources"},
};

const char* MedalName(int i) {
    return s_medals[i].name;
}

const char* MedalDesc(int i) {
    return s_medals[i].desc;
}

static void CheckMedals(void) {
    Economy* e = &G.eco;
    int thrill = 0, trees = 0, energy = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];

        if (d->kind == KIND_VENUE && (d->tags & TAG_THRILL)) {
            thrill++;
        }

        if (strcmp(d->id, "tree") == 0 || strcmp(d->id, "pine") == 0 ||
            strcmp(d->id, "palm") == 0) {
            trees++;
        }

        if (d->kind == KIND_ENERGY) {
            energy++;
        }
    }

    bool got[9] = {
        e->population >= 10,  e->population >= 30,  e->population >= 75,
        e->population >= 150, e->population >= 300, e->population >= 20 && e->avgHappiness >= 80,
        e->money >= 100000,   thrill >= 5,          trees >= 60 && energy >= 3,
    };

    for (int i = 0; i < 9; i++) {
        if (got[i] && !(e->medals & (1 << i))) {
            e->medals |= 1 << i;
            float reward = 1000.0f * (i + 1);
            e->money += reward;
            Notify(TextFormat("Medal earned: %s! Bonus %s", s_medals[i].name, FmtMoney(reward)),
                   EMO_STAR, GOLD, -1, -1);
            LogEvent("Medal: %s", s_medals[i].name);
            PlaySfx(SFX_MEDAL);

            for (int k = 0; k < 24; k++) {
                FxSpawn(FX_STAR,
                        Vector3Add(G.rig.target, (Vector3){RandRange(-2, 2), RandRange(0.5f, 2),
                                                           RandRange(-2, 2)}),
                        (Vector3){RandRange(-1, 1), RandRange(1, 2.5f), RandRange(-1, 1)}, 2.0f,
                        0.2f, GOLD);
            }
        }
    }

    int r = TownRank();

    if (r > e->rank) {
        e->rank = r;
        Notify(TextFormat("%s is now a %s!", e->townName, RankName(r)), EMO_STARS, GOLD, -1, -1);
        LogEvent("Town rank: %s", RankName(r));
        PlaySfx(SFX_FANFARE);
    }
}

/* ------------------------------------------------------------------ */
/* Events                                                               */
/* ------------------------------------------------------------------ */
static void StartFire(void) {
    static int cands[MAX_BUILDINGS * 2]; /* factories are listed twice */
    int n = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive || b->onFire > 0) {
            continue;
        }

        BuildingKind k = DEFS[b->def].kind;

        if (k == KIND_DECOR || k == KIND_CEMETERY) {
            continue;
        }

        cands[n++] = i;

        if (k == KIND_WORK) {
            cands[n++] = i; /* factories are riskier */
        }
    }

    if (n == 0) {
        return;
    }

    int bi = cands[RandInt(0, n - 1)];
    Building* b = &G.buildings[bi];
    Tile* t = TileAt(b->x, b->z);

    if (t && t->coverage[SERVICE_FIRE] > 0.3f && RandF() < 0.5f) {
        return; /* prevented by inspections */
    }

    b->onFire = 1;
    Notify(TextFormat("FIRE at %s! Build a Fire Station nearby or it will burn down.", b->name),
           EMO_ALERT, RED, bi, -1);
    LogEvent("Fire broke out at %s", b->name);
    VehicleDispatch("cars/firetruck", bi);
}

static void SpawnVisitor(int npcType) {
    int ex, ez;

    if (!RoadEdgeTile(&ex, &ez)) {
        return;
    }

    int i = CitizenSpawn(-1, false);

    if (i < 0) {
        return;
    }

    Citizen* c = &G.citizens[i];
    c->npc = npcType;
    c->home = -1;
    c->state = CS_IDLE;
    c->stateTimer = 0;
    c->pos = TileCenter(ex, ez);
    c->target = -1;
    c->money = npcType == 2 ? RandRange(50, 140) : 0;

    if (npcType == 1) {
        c->model = 20;
        snprintf(c->name, sizeof(c->name), "Shady Raider");
    } else if (npcType == 2) {
        bool museum = false;

        for (int b = 0; b < G.buildingCount; b++) {
            if (G.buildings[b].alive && strcmp(DEFS[G.buildings[b].def].id, "spacemuseum") == 0) {
                museum = true;
            }
        }

        if (G.eco.halloween && IsNight()) {
            c->model = 23;
            snprintf(c->name, sizeof(c->name), "Friendly Zombie");
        } else if (museum && RandF() < 0.3f) {
            c->model = 21;
            snprintf(c->name, sizeof(c->name), "Zorb the Tourist");
        } else {
            char* sp = strchr(c->name, ' ');

            if (sp) {
                snprintf(sp, sizeof(c->name) - (size_t)(sp - c->name), " (tourist)");
            }
        }
    }
}

static void Hourly(void) {
    Economy* e = &G.eco;
    int hour = (int)(e->minuteOfDay / 60);

    /* population growth: newcomers if there is housing and the town is attractive
   */
    int capacity = 0, residents = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive || DEFS[b->def].kind != KIND_HOME || b->built < 1 || b->entX < 0) {
            continue;
        }

        capacity += DEFS[b->def].capacity;
    }

    int jobless = 0, adults = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        const Citizen* c = &G.citizens[i];

        if (c->alive && c->npc == 0) {
            residents++;

            if (c->age >= 16 && c->age < 67) {
                adults++;
                jobless += c->job < 0;
            }
        }
    }

    /* jobs: newcomers need work, or they slowly run out of money */
    int jobs = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        const Building* b = &G.buildings[i];

        if (b->alive && b->built >= 1 && b->entX >= 0) {
            jobs += DEFS[b->def].jobs;
        }
    }

    e->jobsTotal = jobs;
    e->jobsFilled = adults - jobless;
    G.town.jobless = jobless;

    e->housingTotal = capacity;
    int free = capacity - residents;

    /* newcomers only come to a town people actually enjoy living in */
    float appeal =
        (e->population > 0 ? e->avgHappiness : 70) + (e->rating - 50) * 0.3f - e->taxRate * 80 + 8;

    bool workAvailable = jobless < 3 + adults / 10;

    /* crowded homes push capacity - residents below the real number of free
     * beds; newcomers only take homes that are not full, so count those */
    static int count[MAX_BUILDINGS];
    memset(count, 0, sizeof(count));

    for (int i = 0; i < MAX_CITIZENS; i++) {
        const Citizen* c = &G.citizens[i];

        if (c->alive && c->npc == 0 && c->home >= 0 && c->home < MAX_BUILDINGS) {
            count[c->home]++;
        }
    }

    free = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        const Building* b = &G.buildings[i];

        if (b->alive && DEFS[b->def].kind == KIND_HOME && b->built >= 1 && b->entX >= 0 &&
            count[i] < DEFS[b->def].capacity) {
            free += DEFS[b->def].capacity - count[i];
        }
    }

    G.housing.freeBeds = free;
    bool wantIn = hour >= 7 && hour <= 21 && appeal > 55 && e->money >= 0 && workAvailable;
    Housing* hs = &G.housing;

    /* people who would move here but find no home join a waiting list; it
     * empties into the town as soon as homes are built, and people give up on
     * it when the town stops being appealing or has no work */
    if (wantIn && free <= 0) {
        float cap = 10 + e->population * 0.2f;
        hs->waiting = fminf(cap, hs->waiting + (appeal > 72 ? 1.0f : 0.5f));

        if (hs->waiting >= 5 && e->dayIndex > hs->nagDay && hour >= 9) {
            hs->nagDay = e->dayIndex;
            Notify(TextFormat("%d people want to move here. Build more homes!", (int)hs->waiting),
                   EMO_EXCLAIM, GOLD, -1, -1);
        }
    } else if (!wantIn && hour >= 7 && hour <= 21) {
        hs->waiting *= 0.9f;

        if (hs->waiting < 0.5f) {
            hs->waiting = 0;
        }
    }

    if (free > 0 && wantIn) {
        int arrivals = 1 + (appeal > 72 ? RandInt(0, 2) : 0) + (free > 20 && appeal > 65 ? 1 : 0);
        int queued = (int)hs->waiting < 3 ? (int)hs->waiting : 3;
        arrivals += queued;
        hs->waiting -= (float)queued;

        for (int a = 0; a < arrivals && free > 0; a++) {
            /* pick a home with room */
            int homes[MAX_BUILDINGS], hn = 0;

            for (int i = 0; i < G.buildingCount; i++) {
                Building* b = &G.buildings[i];

                if (!b->alive || DEFS[b->def].kind != KIND_HOME || b->built < 1 || b->entX < 0) {
                    continue;
                }

                int r = 0;

                for (int k = 0; k < MAX_CITIZENS; k++) {
                    if (G.citizens[k].alive && G.citizens[k].npc == 0 && G.citizens[k].home == i) {
                        r++;
                    }
                }

                if (r < DEFS[b->def].capacity) {
                    homes[hn++] = i;
                }
            }

            if (hn == 0) {
                break;
            }

            int home = homes[RandInt(0, hn - 1)];
            int ci = CitizenSpawn(home, true);

            if (ci >= 0) {
                free--;
                e->arrivals++;

                if (RandF() < 0.35f) {
                    Notify(TextFormat("%s moved into %s.", G.citizens[ci].name,
                                      G.buildings[home].name),
                           EMO_HAPPY, LIME, home, ci);
                }

                LogEvent("%s moved in", G.citizens[ci].name);
            }
        }
    }

    /* fires */
    if (e->dayIndex >= 2 && e->population >= 15 && RandF() < 0.006f + e->population * 0.00002f) {
        StartFire();
    }

    /* raiders at night */
    float raidChance = PolicyOn(POLICY_WATCH) ? 0.04f : 0.12f;

    if ((hour >= 22 || hour <= 3) && e->population > 15 && RandF() < raidChance) {
        SpawnVisitor(1);
    }

    /* tourists come for attractions */
    int attractions = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        if (G.buildings[i].alive && DEFS[G.buildings[i].def].kind == KIND_VENUE &&
            DEFS[G.buildings[i].def].price > 0) {
            attractions++;
        }
    }

    if (attractions > 0 && hour >= 9 && hour <= 21 &&
        RandF() < 0.025f * fminf(attractions, 10) * (e->rating / 60.0f) *
                      (PolicyOn(POLICY_TOURISM) ? 2.0f : 1.0f)) {
        for (int k = RandInt(1, 3); k > 0; k--) {
            SpawnVisitor(2);
        }
    }

    if (e->halloween && IsNight() && RandF() < 0.3f) {
        SpawnVisitor(2);
    }

    CheckMedals();
}

void EconomyNewDay(void) {
    Economy* e = &G.eco;

    /* daily upkeep & rent */
    float upkeep = 0, rent = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        upkeep += DEFS[b->def].upkeep * 6.0f;
        b->revenueToday = 0;
        b->visitsToday = 0;
    }

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive || c->npc || c->home < 0) {
            continue;
        }

        float r = 6.0f * (0.5f + e->taxRate * 5);

        if (c->money >= r) {
            c->money -= r;
            rent += r;
        } else {
            c->happiness -= 5;
            CitizenThink(c, "I can't pay my rent!", EMO_SAD);
        }
    }

    e->money += rent;
    e->incomeToday += rent;
    e->money -= upkeep;
    e->expensesToday += upkeep;

    /* policies are paid daily; a town in debt can't keep them running */
    if (G.policies) {
        if (e->money < 0) {
            G.policies = 0;
            Notify("The treasury is empty: all town policies were suspended.", EMO_ALERT, ORANGE,
                   -1, -1);
            LogEvent("Policies suspended (debt)");
        } else {
            float pc = PoliciesDailyCost();
            e->money -= pc;
            e->expensesToday += pc;
        }
    }

    /* history */
    if (e->historyCount >= 30) {
        memmove(e->history, e->history + 1, sizeof(float) * 29);
        memmove(e->popHistory, e->popHistory + 1, sizeof(float) * 29);
        memmove(e->happyHistory, e->happyHistory + 1, sizeof(float) * 29);
        e->historyCount = 29;
    }

    e->history[e->historyCount] = e->money;
    e->popHistory[e->historyCount] = (float)e->population;
    e->happyHistory[e->historyCount] = e->avgHappiness;
    e->historyCount++;
    e->incomeYesterday = e->incomeToday;
    e->expensesYesterday = e->expensesToday;
    e->incomeToday = e->expensesToday = 0;

    /* rating */
    float beauty = 0;
    int tiles = 0;

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            if (G.tiles[x][z].building >= 0 || G.tiles[x][z].way) {
                beauty += G.tiles[x][z].beauty;
                tiles++;
            }
        }
    }

    beauty = tiles ? beauty / tiles : 0;
    int venues = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        if (G.buildings[i].alive && DEFS[G.buildings[i].def].kind == KIND_VENUE) {
            venues++;
        }
    }

    bool hall = CountBuildings(DefFind("townhall")) > 0;
    e->rating = Clamp(
        e->avgHappiness * 0.55f + fminf(venues, 8) * 2.5f + beauty * 3 + (hall ? 8 : 0), 0, 100);

    /* seasons */
    Season old = G.season;
    G.season = (Season)((e->dayIndex / DAYS_PER_SEASON) % 4);
    int dayInSeason = e->dayIndex % DAYS_PER_SEASON;
    e->halloween = G.season == SEASON_AUTUMN && dayInSeason >= DAYS_PER_SEASON - 2;
    e->festive = G.season == SEASON_WINTER;

    if (old != G.season) {
        const char* msg[] = {"Spring has sprung! Flowers everywhere.",
                             "Summer is here! Rides and water attractions are extra popular.",
                             "Autumn leaves are falling. Spooky season approaches...",
                             "Winter! Festive decorations shine brighter."};
        Notify(msg[G.season], G.season == SEASON_WINTER ? EMO_STAR : EMO_HAPPY, SKYBLUE, -1, -1);
        LogEvent("%s begins", SeasonName(G.season));
        G.roadsDirty = true;
    }

    if (e->halloween && dayInSeason == DAYS_PER_SEASON - 2) {
        Notify("Halloween! Zombies wander at night. Spooky fans are thrilled.", EMO_SWIRL, ORANGE,
               -1, -1);
    }

    if (e->money < 0) {
        Notify("You're in debt! Cut costs or raise taxes.", EMO_ALERT, RED, -1, -1);
    }
    /* litter slowly fades, bins clean nearby */
    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            G.tiles[x][z].litter =
                fmaxf(0, G.tiles[x][z].litter - (PolicyOn(POLICY_SWEEPERS) ? 2.0f : 0.3f));
        }
    }

    WorldUpdateFields();
}

void EconomyUpdate(float dtMin) {
    Economy* e = &G.eco;
    s_coinFxTimer -= GetFrameTime();

    if (dtMin <= 0) {
        return;
    }

    int prevHour = (int)(e->minuteOfDay / 60);
    e->minuteOfDay += dtMin;
    e->day += dtMin / MINUTES_PER_DAY;

    if (e->minuteOfDay >= MINUTES_PER_DAY) {
        e->minuteOfDay -= MINUTES_PER_DAY;
        e->dayIndex++;
        EconomyNewDay();
    }

    int hour = (int)(e->minuteOfDay / 60);

    if (hour != prevHour) {
        Hourly();
    }

    /* energy production and fires */
    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];

        if (b->built < 1) {
            b->built = fminf(1, b->built + dtMin / 90.0f);
        }

        if (d->kind == KIND_ENERGY && b->built >= 1) {
            bool solar = strcmp(d->id, "solar") == 0;
            float f = solar ? DaylightFactor() * 2.0f : (0.6f + 0.4f * sinf(G.time * 0.1f + i));
            float inc = d->income / 24.0f * dtMin / 60.0f * f;
            b->revenueToday += inc;
            Earn(inc, BuildingCenter(b), false);
        }

        if (b->onFire > 0) {
            b->onFire += dtMin;
            Tile* t = TileAt(b->x, b->z);

            /* covered by a fire station but no truck could reach: firefighters arrive
       * on foot */
            if (t && t->coverage[SERVICE_FIRE] > 0 && b->onFire > 70) {
                b->onFire = 0;
                Notify(TextFormat("Firefighters put out the fire at %s.", b->name), EMO_STAR,
                       SKYBLUE, i, -1);
                continue;
            }

            if (b->onFire > 360) {
                Notify(TextFormat("%s burned down!", b->name), EMO_HEART_BROKEN, RED, -1, -1);
                LogEvent("%s burned down", b->name);
                int x = b->x, z = b->z;
                RemoveBuilding(i, false);
                PlaceBuilding(DefCatalog("graveyard/debris"), x, z, RandInt(0, 3), true);
            }
        }
    }

    RequestsUpdate(dtMin);
}
