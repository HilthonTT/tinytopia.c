/*
 * Town requests: every few hours a resident asks the mayor for something the
 * town actually lacks ("We're hungry! Build another place to eat."). Meet it
 * before the deadline for cash and a town-wide mood boost; miss it and people
 * grumble. Requests give the sandbox short, readable goals and point the
 * player at whatever is hurting the town right now.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"

#define REQ_FIRST_DELAY 120.0f /* game minutes before the first request */

static bool Works(const Building* b) {
    return b->alive && b->built >= 1.0f && b->entX >= 0 && b->onFire <= 0;
}

static int CountProgress(int type, int param) {
    int n = 0;

    switch (type) {
        case REQ_HOMES:
            return G.eco.housingTotal;
        case REQ_JOBS:
            return G.eco.jobsTotal;
        case REQ_HAPPY:
            return (int)G.eco.avgHappiness;
        case REQ_POP:
            return G.eco.population;
        default:
            break;
    }

    for (int i = 0; i < G.buildingCount; i++) {
        const Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];

        switch (type) {
            case REQ_NEED:
                n += Works(b) && (d->kind == KIND_SHOP || d->kind == KIND_VENUE) &&
                     d->gain[param] > 0;
                break;
            case REQ_THRILL:
                n += Works(b) && d->kind == KIND_VENUE && (d->tags & TAG_THRILL);
                break;
            case REQ_SERVICE:
                n += Works(b) && (int)d->service == param;
                break;
            case REQ_TREES:
                n += d->kind == KIND_DECOR && d->beauty > 0;
                break;
        }
    }

    return n;
}

int RequestProgress(void) {
    return CountProgress(G.town.type, G.town.param);
}

const char* RequestTitle(void) {
    switch (G.town.type) {
        case REQ_NEED: {
            static const char* t[NEED_COUNT] = {"Food, please!",
                                                "Something to do",
                                                "Places to meet",
                                                "More toilets",
                                                "More shops",
                                                "",
                                                ""};
            return G.town.param >= 0 && G.town.param < NEED_COUNT ? t[G.town.param] : "";
        }
        case REQ_HOMES:
            return "More homes";
        case REQ_JOBS:
            return "More jobs";
        case REQ_THRILL:
            return "A new thrill ride";
        case REQ_SERVICE:
            return "Public services";
        case REQ_TREES:
            return "A greener town";
        case REQ_HAPPY:
            return "Cheer everyone up";
        case REQ_POP:
            return "Grow the town";
        default:
            return "";
    }
}

/* is there something the player could build right now to serve this? */
static bool CanServe(int type, int param) {
    for (int i = 0; i < DEF_COUNT; i++) {
        const BuildingDef* d = &DEFS[i];

        if (d->unlockPop > G.eco.population || d->cat == CAT_CATALOG) {
            continue;
        }

        bool ok = false;

        switch (type) {
            case REQ_NEED:
                ok = (d->kind == KIND_SHOP || d->kind == KIND_VENUE) && d->gain[param] > 0;
                break;
            case REQ_THRILL:
                ok = d->kind == KIND_VENUE && (d->tags & TAG_THRILL);
                break;
            case REQ_SERVICE:
                ok = (int)d->service == param;
                break;
            default:
                ok = true;
        }

        if (ok && d->cost <= fmaxf(G.eco.money, 0) + 2000) {
            return true;
        }
    }

    return false;
}

static const char* NeedPlea(int need) {
    switch (need) {
        case NEED_HUNGER:
            return "We're hungry! Build another place to eat.";
        case NEED_FUN:
            return "This town is so boring. Build something fun to do!";
        case NEED_SOCIAL:
            return "We never see our friends. Build a plaza, park or restaurant.";
        case NEED_HYGIENE:
            return "Where are the toilets?! We need more of them.";
        case NEED_SHOPPING:
            return "Nowhere to shop! Build another shop or market.";
        default:
            return "We need more places to go.";
    }
}

static const char* ServicePlea(int s) {
    switch (s) {
        case SERVICE_HEALTH:
            return "People keep getting sick. Please build a clinic!";
        case SERVICE_FIRE:
            return "What if there's a fire? Build a fire station.";
        case SERVICE_POLICE:
            return "Raiders scare us at night. Build a police station.";
        case SERVICE_WATER:
            return "Our showers are a trickle. Build a water tower!";
        default:
            return "We need better services.";
    }
}

static void Start(int type, int param, int goalDelta, float hours, float rewardMul,
                  const char* text) {
    Town* t = &G.town;
    t->type = type;
    t->param = param;
    t->start = CountProgress(type, param);
    t->goal = type == REQ_HAPPY ? goalDelta : t->start + goalDelta;
    t->duration = t->minutesLeft = hours * 60;
    t->reward = roundf((300 + G.eco.population * 9) * rewardMul / 50) * 50;
    snprintf(t->text, sizeof t->text, "%s", text);

    /* a resident makes the request */
    int pick = -1, seen = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        const Citizen* c = &G.citizens[i];

        if (c->alive && c->npc == 0 && c->age >= 16 && RandInt(0, seen++) == 0) {
            pick = i;
        }
    }

    t->askerIdx = pick;
    snprintf(t->asker, sizeof t->asker, "%s", pick >= 0 ? G.citizens[pick].name : "The council");

    if (pick >= 0) {
        CitizenThink(&G.citizens[pick], "I asked the mayor for help!", EMO_IDEA);
    }

    Notify(TextFormat("New request from %s: %s", t->asker, RequestTitle()), EMO_IDEA,
           (Color){90, 170, 255, 255}, -1, pick);
    LogEvent("Request: %s", RequestTitle());
}

/* pick what the town needs most, with a little variety */
static void NewRequest(void) {
    int pop = G.eco.population;

    if (pop < 5) {
        return;
    }

    float avg[NEED_COUNT] = {0};
    int n = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        const Citizen* c = &G.citizens[i];

        if (c->alive && c->npc == 0) {
            n++;

            for (int k = 0; k < NEED_COUNT; k++) {
                avg[k] += c->needs[k];
            }
        }
    }

    for (int k = 0; k < NEED_COUNT; k++) {
        avg[k] = n ? avg[k] / n : 100;
    }

    struct {
        int type, param;
        float weight;
    } cand[24];

    int cn = 0;
#define ADD(T, P, W)                                \
    do {                                            \
        if ((W) > 0 && cn < 24 && CanServe(T, P)) { \
            cand[cn].type = T;                      \
            cand[cn].param = P;                     \
            cand[cn].weight = W;                    \
            cn++;                                   \
        }                                           \
    } while (0)

    static const int needs[] = {NEED_HUNGER, NEED_FUN, NEED_SOCIAL, NEED_HYGIENE, NEED_SHOPPING};

    for (int i = 0; i < 5; i++) {
        int k = needs[i];
        ADD(REQ_NEED, k, avg[k] < 70 ? (70 - avg[k]) * 0.25f : 0.6f);
    }

    int adults = G.eco.jobsFilled + G.town.jobless;
    ADD(REQ_JOBS, 0, G.town.jobless > 2 + adults / 12 ? 6 + G.town.jobless * 0.3f : 0);
    int free = G.eco.housingTotal - pop;
    ADD(REQ_HOMES, 0, free < 3 && G.eco.avgHappiness > 60 ? 5 : 0.5f);

    if (pop >= 20) {
        static const int svc[] = {SERVICE_HEALTH, SERVICE_FIRE, SERVICE_POLICE, SERVICE_WATER};

        for (int i = 0; i < 4; i++) {
            ADD(REQ_SERVICE, svc[i], CountProgress(REQ_SERVICE, svc[i]) == 0 ? 3 : 0);
        }

        ADD(REQ_THRILL, 0, 1.5f);
    }

    ADD(REQ_TREES, 0, 1.2f);
    ADD(REQ_HAPPY, 0, G.eco.avgHappiness < 80 ? 1.2f : 0);
    ADD(REQ_POP, 0, free >= 6 ? 1.5f : 0);
#undef ADD

    /* never ask for the same thing twice in a row */
    float total = 0;

    for (int i = 0; i < cn; i++) {
        if (cand[i].type == G.town.type && cand[i].param == G.town.param) {
            cand[i].weight *= 0.2f;
        }

        total += cand[i].weight;
    }

    if (cn == 0 || total <= 0) {
        return;
    }

    float r = RandF() * total;
    int pick = cn - 1;

    for (int i = 0; i < cn; i++) {
        r -= cand[i].weight;

        if (r <= 0) {
            pick = i;
            break;
        }
    }

    int type = cand[pick].type, param = cand[pick].param;
    int big = pop >= 120 ? 1 : 0; /* bigger towns, bigger asks */

    switch (type) {
        case REQ_NEED:
            Start(type, param, 1 + big, 24, 1.0f, NeedPlea(param));
            break;
        case REQ_JOBS: {
            int want = G.town.jobless < 6 ? 6 : (G.town.jobless > 30 ? 30 : G.town.jobless);
            Start(type, 0, want, 24, 1.2f,
                  TextFormat("%d of us can't find work. Add %d jobs: shops, venues or industry.",
                             G.town.jobless, want));
            break;
        }
        case REQ_HOMES: {
            int want = 8 + pop / 15;
            Start(type, 0, want, 24, 0.8f,
                  TextFormat("My cousins want to move here! Add homes for %d people.", want));
            break;
        }
        case REQ_SERVICE:
            Start(type, param, 1, 30, 1.3f, ServicePlea(param));
            break;
        case REQ_THRILL:
            Start(type, 0, 1, 36, 1.6f, "I want screaming-fast fun! Build a thrill ride.");
            break;
        case REQ_TREES:
            Start(type, 0, 6, 18, 0.6f, "Our streets look bare. Plant 6 trees, flowers or decor.");
            break;
        case REQ_HAPPY: {
            int goal = (int)G.eco.avgHappiness + 6;
            goal = goal > 85 ? 85 : goal;
            Start(type, 0, goal, 30, 1.4f,
                  TextFormat("Life could be better. Raise town happiness to %d%%.", goal));
            break;
        }
        case REQ_POP: {
            int want = 6 + pop / 8;
            Start(type, 0, want, 36, 1.2f,
                  TextFormat("Let's be a bigger town! Welcome %d new residents.", want));
            break;
        }
    }
}

static void MoodAll(float bonus, int minutes) {
    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (c->alive && c->npc == 0) {
            c->moodBonus = bonus;
            c->moodBonusTimer = minutes;
        }
    }
}

static void Finish(bool won) {
    Town* t = &G.town;

    if (won) {
        t->completed++;
        t->streak++;
        float mul = 1.0f + 0.25f * (t->streak - 1 < 4 ? t->streak - 1 : 4);
        float reward = t->reward * mul;
        G.eco.money += reward;
        G.eco.incomeToday += reward;
        G.eco.rating = fminf(100, G.eco.rating + 3);
        MoodAll(10, 8 * 60);
        Notify(TextFormat("Request done: %s! +%s%s", RequestTitle(), FmtMoney(reward),
                          t->streak > 1 ? TextFormat("  (streak x%d)", t->streak) : ""),
               EMO_STARS, GOLD, -1, -1);
        LogEvent("Request done: %s (+%s)", RequestTitle(), FmtMoney(reward));
        PlaySfx(SFX_MEDAL);

        for (int k = 0; k < 30; k++) {
            FxSpawn(FX_STAR,
                    Vector3Add(G.rig.target, (Vector3){RandRange(-2.5f, 2.5f), RandRange(0.5f, 2),
                                                       RandRange(-2.5f, 2.5f)}),
                    (Vector3){RandRange(-1, 1), RandRange(1, 2.5f), RandRange(-1, 1)}, 2.0f, 0.2f,
                    GOLD);
        }

        if (t->askerIdx >= 0 && G.citizens[t->askerIdx].alive) {
            CitizenThink(&G.citizens[t->askerIdx], "The mayor listened. Best mayor ever!",
                         EMO_HEARTS);
        }
    } else {
        t->failed++;
        t->streak = 0;
        G.eco.rating = fmaxf(0, G.eco.rating - 4);
        MoodAll(-8, 6 * 60);
        Notify(TextFormat("Request missed: %s. Residents are disappointed.", RequestTitle()),
               EMO_SAD, ORANGE, -1, -1);
        LogEvent("Request missed: %s", RequestTitle());

        if (t->askerIdx >= 0 && G.citizens[t->askerIdx].alive) {
            CitizenThink(&G.citizens[t->askerIdx], "The mayor ignored us...", EMO_HEART_BROKEN);
        }
    }

    t->lastWon = won;
    t->flash = 3.0f;
    t->type = REQ_NONE;
    t->cooldown = RandRange(150, 300);
}

void RequestsReset(void) {
    memset(&G.town, 0, sizeof G.town);
    G.town.type = REQ_NONE;
    G.town.askerIdx = -1;
    G.town.cooldown = REQ_FIRST_DELAY;
}

void RequestsUpdate(float dtMin) {
    Town* t = &G.town;

    if (dtMin <= 0) {
        return;
    }

    if (t->type == REQ_NONE) {
        t->cooldown -= dtMin;

        if (t->cooldown <= 0) {
            NewRequest();
            t->cooldown = 60; /* nothing to ask yet: look again in an hour */
        }

        return;
    }

    if (t->askerIdx >= 0 && !G.citizens[t->askerIdx].alive) {
        t->askerIdx = -1;
    }

    if (RequestProgress() >= t->goal) {
        Finish(true);
        return;
    }

    t->minutesLeft -= dtMin;

    if (t->minutesLeft <= 0) {
        Finish(false);
    }
}
