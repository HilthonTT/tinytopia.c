/*
 * Tinytopia entry point.
 *
 *   tinytopia [--demo] [--hour H] [--season S] [--screenshot FRAMES FILE]
 *             [--cam X Z DIST YAW] [--select-citizen] [--no-shadows]
 *             [--size W H] [--window N] [--tab N] [--simulate-days D] [--no-ui]
 *             [--policies MASK] [--bench FRAMES] [--mute]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

static int CmpFloat(const void* a, const void* b) {
    float x = *(const float*)a, y = *(const float*)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

int main(int argc, char** argv) {
    bool demo = false, selectCitizen = false, noShadows = false, msaa = false, noPost = false,
         noUi = false, mute = false;
    int shotFrames = 0, selectBuilding = -1, window = -1, winW = 1440, winH = 860;
    const char* shotFile = NULL;
    float hour = -1, camX = -1, camZ = -1, camDist = -1, camYaw = -1000;
    int season = -1, speed = -1, tab = -1, policies = -1, benchFrames = 0;
    float simDays = 0;
    const char *buildId = NULL, *saveFile = NULL, *loadFile = NULL;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--demo")) {
            demo = true;
        } else if (!strcmp(argv[i], "--hour") && i + 1 < argc) {
            hour = (float)atof(argv[++i]);
        } else if (!strcmp(argv[i], "--season") && i + 1 < argc) {
            season = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--speed") && i + 1 < argc) {
            speed = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--policies") && i + 1 < argc) {
            policies = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--tab") && i + 1 < argc) {
            tab = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--select-citizen")) {
            selectCitizen = true;
        } else if (!strcmp(argv[i], "--select-building") && i + 1 < argc) {
            selectBuilding = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--window") && i + 1 < argc) {
            window = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--no-shadows")) {
            noShadows = true;
        } else if (!strcmp(argv[i], "--no-ui")) {
            noUi = true;
        } else if (!strcmp(argv[i], "--no-post")) {
            noPost = true;
        } else if (!strcmp(argv[i], "--bench") && i + 1 < argc) {
            benchFrames = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--mute")) {
            mute = true;
        } else if (!strcmp(argv[i], "--msaa")) {
            msaa = true;
        } else if (!strcmp(argv[i], "--save") && i + 1 < argc) {
            saveFile = argv[++i];
        } else if (!strcmp(argv[i], "--load") && i + 1 < argc) {
            loadFile = argv[++i];
        } else if (!strcmp(argv[i], "--build") && i + 1 < argc) {
            buildId = argv[++i];
        } else if (!strcmp(argv[i], "--simulate-days") && i + 1 < argc) {
            simDays = (float)atof(argv[++i]);
        } else if (!strcmp(argv[i], "--screenshot") && i + 2 < argc) {
            shotFrames = atoi(argv[++i]);
            shotFile = argv[++i];
        } else if (!strcmp(argv[i], "--size") && i + 2 < argc) {
            winW = atoi(argv[++i]);
            winH = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--cam") && i + 4 < argc) {
            camX = (float)atof(argv[++i]);
            camZ = (float)atof(argv[++i]);
            camDist = (float)atof(argv[++i]);
            camYaw = (float)atof(argv[++i]);
        }
    }

    SetTraceLogLevel(LOG_ERROR);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (benchFrames ? 0 : FLAG_VSYNC_HINT) |
                   (msaa ? FLAG_MSAA_4X_HINT : 0));
    InitWindow(winW < 1100 ? 1100 : winW, winH < 700 ? 700 : winH, GAME_TITLE);
    SetWindowMinSize(1100, 700);
    SetExitKey(KEY_NULL);
    SetTargetFPS(benchFrames ? 0 : 60);

    G.settings.shadows = !noShadows;
    G.settings.postfx = !noPost;
    G.settings.hideUi = noUi;
    G.settings.sfxVol = 0.7f;
    G.settings.musicVol = 0.5f;
    G.settings.showFps = shotFile == NULL;

    AssetsInit();

    /* scripted runs (benchmarks, screenshots) stay silent */
    if (mute || benchFrames || shotFile) {
        SetMasterVolume(0.0f);
    }

    DefsInit();
    RenderInit();
    UiInit();
    CameraInit();
    G.screen = SCREEN_TITLE;

    if (demo || shotFile) {
        GameNew("Tinytopia", "BE", 1234);

        if (demo) {
            GameBuildDemo();
        }
    }

    if (loadFile && !LoadGame(loadFile)) {
        fprintf(stderr, "could not load %s\n", loadFile);
        return 1;
    }

    if (hour >= 0) {
        G.eco.minuteOfDay = hour * 60;
    }

    if (season >= 0 && season <= SEASON_WINTER) {
        G.season = (Season)season;
        G.eco.dayIndex = season * DAYS_PER_SEASON;
    }

    if (speed >= 0) {
        G.eco.speed = speed;
    }

    if (policies >= 0) {
        G.policies = (unsigned)policies & ((1u << POLICY_COUNT) - 1);
        WorldUpdateFields();
    }

    if (tab >= 0) {
        G.ui.tab = (BuildCategory)tab;
    }

    if (camX >= 0) {
        G.rig.target = (Vector3){camX, 0, camZ};
        G.rig.dist = G.rig.targetDist = camDist;
        G.rig.yaw = G.rig.targetYaw = camYaw;
    }

    if (getenv("TT_PITCH")) {
        G.rig.pitch = (float)atof(getenv("TT_PITCH"));
    }

    if (selectBuilding >= 0) {
        G.ui.selectedBuilding = selectBuilding;
    }

    if (buildId) {
        G.ui.tool = !strcmp(buildId, "road") ? TOOL_ROAD : TOOL_BUILD;
        G.ui.buildDef = DefFind(buildId);
        SetMousePosition(GetScreenWidth() / 2, GetScreenHeight() / 2);
    }

    if (window >= 0) {
        if (window == 99) {
            G.screen = SCREEN_TITLE;
        } else {
            UiOpenWindow(window);
        }
    }

    if (simDays > 0) {
        /* fast-forward the simulation without rendering (testing & balancing) */
        int steps = (int)(simDays * MINUTES_PER_DAY / 2.0f);
        int lastDay = -1;
        G.eco.speed = 1;

        for (int s = 0; s < steps; s++) {
            G.time += 0.5f;
            EconomyUpdate(2.0f);
            CitizensUpdate(2.0f, 0.5f);
            VehiclesUpdate(2.0f, 0.5f);
            PetsUpdate(2.0f, 0.5f);

            if (G.eco.dayIndex != lastDay) {
                lastDay = G.eco.dayIndex;
                int alive = 0;

                for (int b = 0; b < G.buildingCount; b++) {
                    alive += G.buildings[b].alive;
                }

                printf(
                    "day %2d %-6s pop %3d happy %5.1f money %9.0f in %7.0f out %7.0f "
                    "rating %4.1f bld %d births %d deaths %d left %d arrived %d "
                    "waiting %d crowded %d wantOwn %d\n",
                    G.eco.dayIndex + 1, SeasonName(G.season), G.eco.population, G.eco.avgHappiness,
                    G.eco.money, G.eco.incomeYesterday, G.eco.expensesYesterday, G.eco.rating,
                    alive, G.eco.births, G.eco.deaths, G.eco.departures, G.eco.arrivals,
                    (int)G.housing.waiting, G.housing.crowded, G.housing.wantOwn);
                if (getenv("TT_DEBUG")) {
                    for (int c = 0; c < MAX_CITIZENS; c++) {
                        Citizen* z = &G.citizens[c];

                        if (!z->alive) {
                            continue;
                        }

                        printf(
                            "   %-18s h%5.1f st%d act%-2d home%3d job%3d tgt%3d path%d/%d "
                            "unh%5.0f needs",
                            z->name, z->happiness, z->state, z->act, z->home, z->job, z->target,
                            z->pathPos, z->pathLen, z->unhappyMinutes);
                        for (int n = 0; n < NEED_COUNT; n++) {
                            printf(" %3.0f", z->needs[n]);
                        }

                        printf(" $%.0f %s\n", z->money, z->thought);
                    }
                }
            }
        }

        if (speed >= 0) {
            G.eco.speed = speed;
        }
    }

    if (saveFile) {
        printf("save %s: %s\n", saveFile, SaveGame(saveFile) ? "ok" : "FAILED");
    }

    if (loadFile) {
        int b = 0;

        for (int i = 0; i < G.buildingCount; i++) {
            b += G.buildings[i].alive;
        }

        printf("loaded: pop %d money %.0f day %d buildings %d\n", G.eco.population, G.eco.money,
               G.eco.dayIndex + 1, b);
    }

    int frame = 0;

    /* --bench: orbit the camera with no frame cap and report where the time goes */
    double benchUpdate = 0, benchWorld = 0, benchUi = 0, benchStart = 0;
    float* benchMs = benchFrames ? calloc(benchFrames, sizeof(float)) : NULL;
    const int benchWarmup = 60;

    if (benchFrames) {
        G.screen = SCREEN_GAME;
    }

    while (!WindowShouldClose() && !G.requestQuit) {
        float dt = GetFrameTime();

        if (dt > 0.1f) {
            dt = 0.1f;
        }

        if (shotFile) {
            dt = 1.0f / 30.0f;
        }

        double t0 = GetTime();

        if (benchFrames) {
            dt = 1.0f / 60.0f;
            G.rig.targetYaw += 40.0f * dt;
        }

        BeginDrawing();

        if (G.screen == SCREEN_TITLE) {
            UiUpdateTitle();
            ClearBackground(BLACK);
            UiDrawTitle();
        } else {
            GameUpdate(dt);
            double t1 = GetTime();

            if (selectCitizen && frame == shotFrames - 5) {
                for (int i = 0; i < MAX_CITIZENS; i++) {
                    if (G.citizens[i].alive && G.citizens[i].state == CS_WALKING &&
                        G.citizens[i].npc == 0) {
                        G.ui.selectedCitizen = i;
                        G.rig.target = G.citizens[i].pos;
                        break;
                    }
                }
            }

            if (benchFrames) {
                RenderWorld();
                double t2 = GetTime();
                UiDraw();
                double t3 = GetTime();

                if (frame >= benchWarmup) {
                    benchUpdate += t1 - t0;
                    benchWorld += t2 - t1;
                    benchUi += t3 - t2;
                }
            } else {
                GameDraw();
            }
        }

        EndDrawing();

        if (benchFrames) {
            if (frame == benchWarmup) {
                benchStart = GetTime();
            } else if (frame > benchWarmup) {
                benchMs[frame - benchWarmup - 1] = (float)((GetTime() - t0) * 1000.0);
            }

            if (frame >= benchWarmup + benchFrames) {
                int n = benchFrames;
                double total = GetTime() - benchStart;
                qsort(benchMs, n, sizeof(float), CmpFloat);
                printf("bench %d frames: avg %.2f ms (%.0f fps), p50 %.2f, p95 %.2f, max %.2f\n", n,
                       total * 1000 / n, n / total, benchMs[n / 2], benchMs[n * 95 / 100],
                       benchMs[n - 1]);
                printf("  cpu: update %.2f ms, world %.2f ms, ui %.2f ms (rest is swap/gpu)\n",
                       benchUpdate * 1000 / n, benchWorld * 1000 / n, benchUi * 1000 / n);
                break;
            }
        }

        if (IsKeyPressed(KEY_F12)) {
            TakeScreenshot(TextFormat("tinytopia_%d.png", (int)GetTime()));
        }

        frame++;

        if (shotFile && frame >= shotFrames) {
            TakeScreenshot(shotFile);
            printf("frames %d, fps %d\n", frame, GetFPS());
            break;
        }
    }

    free(benchMs);
    RenderUnload();
    AssetsUnload();
    CloseWindow();
    return 0;
}
