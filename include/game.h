/*
 * Tinytopia - a cozy town & theme-park tycoon built with raylib.
 * Shared types, constants and module interfaces.
 */
#ifndef TINYTOPIA_GAME_H
#define TINYTOPIA_GAME_H

#include "raylib.h"
#include "raymath.h"
#include <stdbool.h>
#include <stdint.h>

#define GAME_TITLE      "Tinytopia"
#define GAME_VERSION    "1.0.0"

/* ------------------------------------------------------------------ */
/* World dimensions                                                     */
/* ------------------------------------------------------------------ */
#define MAP_W           64
#define MAP_H           64
#define MAX_BUILDINGS   2048
#define MAX_CITIZENS    400
#define MAX_VEHICLES    80
#define MAX_PETS        120
#define MAX_FX          512
#define MAX_PATH        512
#define MAX_NOTES       6
#define MAX_LOG         64
#define MAX_PARTS       72
#define MAX_RIDE_PTS    160
#define MAX_VARIANTS    24
#define MAX_FRIENDS     4

#define MINUTES_PER_DAY 1440.0f
#define DAYS_PER_SEASON 7

/* ------------------------------------------------------------------ */
/* Enums                                                                */
/* ------------------------------------------------------------------ */
typedef enum { TERRAIN_GRASS, TERRAIN_SAND, TERRAIN_WATER } Terrain;
typedef enum { WAY_NONE, WAY_ROAD, WAY_PATH } WayType;
typedef enum { DIR_N, DIR_E, DIR_S, DIR_W } Dir;          /* N = -Z, E = +X */

typedef enum {
    NEED_HUNGER, NEED_ENERGY, NEED_FUN, NEED_SOCIAL,
    NEED_HYGIENE, NEED_SHOPPING, NEED_COMFORT, NEED_COUNT
} NeedType;

typedef enum {
    TRAIT_THRILL_SEEKER, TRAIT_FOODIE, TRAIT_NATURE_LOVER, TRAIT_SOCIAL_BUTTERFLY,
    TRAIT_LONER, TRAIT_WORKAHOLIC, TRAIT_LAZY, TRAIT_NIGHT_OWL, TRAIT_ANIMAL_LOVER,
    TRAIT_SPOOKY, TRAIT_GEEK, TRAIT_FRUGAL, TRAIT_NEAT, TRAIT_ATHLETIC, TRAIT_SHOPAHOLIC,
    TRAIT_COUNT
} Trait;

/* Tags used to match venues against citizen traits */
enum {
    TAG_THRILL = 1 << 0, TAG_FOOD = 1 << 1, TAG_NATURE = 1 << 2, TAG_SOCIAL = 1 << 3,
    TAG_SPOOKY = 1 << 4, TAG_GEEK = 1 << 5, TAG_SPORT = 1 << 6, TAG_ANIMAL = 1 << 7,
    TAG_SHOP = 1 << 8, TAG_WATER = 1 << 9, TAG_FESTIVE = 1 << 10, TAG_WORK = 1 << 11
};

typedef enum {
    CAT_ROADS, CAT_HOUSING, CAT_SHOPS, CAT_INDUSTRY, CAT_FUN,
    CAT_PARKS, CAT_SERVICES, CAT_SEASONAL, CAT_CATALOG, CAT_COUNT
} BuildCategory;

typedef enum {
    KIND_DECOR,       /* pure beauty, no road access needed */
    KIND_HOME,
    KIND_SHOP,        /* jobs + sells something */
    KIND_WORK,        /* jobs, produces income */
    KIND_VENUE,       /* attraction, jobs + tickets */
    KIND_SERVICE,     /* coverage radius */
    KIND_CEMETERY,
    KIND_ENERGY
} BuildingKind;

typedef enum {
    SERVICE_NONE, SERVICE_FIRE, SERVICE_HEALTH, SERVICE_POLICE, SERVICE_PETS, SERVICE_WATER
} ServiceType;

typedef enum {
    ANIM_NONE, ANIM_SPIN, ANIM_BOB, ANIM_SWAY, ANIM_PATH /* moves along ride path */
} PartAnim;

typedef enum {
    RIDE_NONE, RIDE_COASTER, RIDE_KARTS, RIDE_TOYTRAIN, RIDE_PETS, RIDE_SHIP
} RideType;

typedef enum {
    TOOL_SELECT, TOOL_BUILD, TOOL_ROAD, TOOL_PATH, TOOL_BULLDOZE, TOOL_TERRAIN
} ToolType;

typedef enum {
    CS_HOME, CS_WALKING, CS_INSIDE, CS_WANDER, CS_IDLE, CS_LEAVING, CS_ARRIVING
} CitizenState;

typedef enum {
    ACT_NONE, ACT_GO_HOME, ACT_SLEEP, ACT_WORK, ACT_EAT, ACT_FUN, ACT_SOCIAL,
    ACT_TOILET, ACT_SHOP, ACT_STROLL, ACT_CLINIC, ACT_ADOPT, ACT_LEAVE_TOWN
} Activity;

typedef enum {
    EMO_NONE, EMO_HAPPY, EMO_SAD, EMO_ANGRY, EMO_HEART, EMO_HEARTS, EMO_HEART_BROKEN,
    EMO_SLEEP, EMO_CASH, EMO_MUSIC, EMO_DROP, EMO_EXCLAIM, EMO_QUESTION, EMO_STAR,
    EMO_STARS, EMO_CLOUD, EMO_IDEA, EMO_LAUGH, EMO_ANGER, EMO_DOTS, EMO_ALERT, EMO_SWIRL,
    EMO_COUNT
} Emote;

typedef enum {
    SFX_CLICK, SFX_HOVER, SFX_BUILD, SFX_ROAD, SFX_DEMOLISH, SFX_ERROR, SFX_CASH,
    SFX_OPEN, SFX_CLOSE, SFX_MEDAL, SFX_ALERT, SFX_POP, SFX_SWITCH, SFX_TICK, SFX_GLASS,
    SFX_DIG, SFX_FANFARE,
    SFX_COUNT
} SoundId;

typedef enum { SCREEN_TITLE, SCREEN_GAME } ScreenId;

typedef enum { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER } Season;

/* ------------------------------------------------------------------ */
/* Assets                                                               */
/* ------------------------------------------------------------------ */
typedef struct {
    char path[96];          /* "pack/name" (no extension) */
    Model model;
    BoundingBox bounds;
    bool loaded, failed, skinned;
    ModelAnimation *anims;
    int animCount;
} ModelEntry;

typedef struct { const char *pack; const char *name; } ModelRef;

/* A piece of a composite building, in building-local coordinates
 * (footprint centred on origin, front facing +Z). */
typedef struct {
    const char *model;      /* "pack/name" */
    float x, y, z;
    float rot;              /* degrees about Y */
    float scale;
    PartAnim anim;
    float animSpeed;
    int mid;                /* resolved model id */
    float phase;
} Part;

typedef struct {
    const char *id;
    const char *name;
    const char *desc;
    BuildCategory cat;
    BuildingKind kind;
    int w, h;               /* footprint at rotation 0 (x by z) */
    int cost, upkeep;       /* upkeep per day */
    int capacity;           /* residents / visitors at once */
    int jobs;
    int price;              /* ticket price per visit */
    float gain[NEED_COUNT]; /* need restored per visit */
    float visitMinutes;
    unsigned tags;
    float beauty;           /* + makes area nicer */
    float pollution;
    float radius;           /* effect / service radius */
    ServiceType service;
    int unlockPop;
    float income;           /* per worker-hour for WORK buildings */
    float lightRadius;      /* > 0 => emits light at night */
    Color lightColor;
    RideType ride;
    const char *rideStyle;  /* e.g. "steel" for coasters */
    const char *preview;    /* "pack/name" for the 64px thumbnail */
    float scale;            /* default scale for single-model buildings */
    const char *variants[MAX_VARIANTS];
    int variantCount;
    Part parts[MAX_PARTS];
    int partCount;
    int variantIds[MAX_VARIANTS];
    Vector3 ridePath[MAX_RIDE_PTS]; /* closed loop, local coords */
    int ridePathCount;
    float rideLength;
    const char *rideModels[4];      /* [0] = lead car, [1] = following cars */
    int rideModelIds[4];
    int rideCars;
    float rideScale, rideSpeed, rideSpacing, rideYawOffset;
    const char *winterModel; /* optional replacement in winter */
    bool unique;
    bool waterOk;           /* can be placed on water */
} BuildingDef;

typedef struct {
    bool alive;
    int def;
    int x, z;               /* top-left tile */
    int rot;                /* 0..3 */
    int variant;
    int w, h;               /* rotated footprint */
    int entX, entZ;         /* entrance (walkable) tile, -1 if none */
    int visitors;           /* currently inside */
    int residents;
    int workers;
    float revenueToday, revenueTotal;
    int visitsToday, visitsTotal;
    float onFire;           /* > 0 burning, counts minutes */
    float built;            /* 0..1 construction progress */
    float animT;
    float rating;           /* 0..100 rolling satisfaction */
    char name[32];
} Building;

typedef struct {
    bool alive;
    char name[28];
    char flag[4];           /* country code of origin */
    int model;              /* index into citizen model table */
    int traits[2];
    float needs[NEED_COUNT];
    float happiness;
    float money;
    float age;              /* years */
    int home, job;
    CitizenState state;
    Activity act;
    int target;             /* building index */
    int destX, destZ;
    short path[MAX_PATH];   /* encoded tile indices */
    int pathLen, pathPos;
    Vector3 pos;
    float yaw;
    float speed;
    int anim;
    float animTime;
    float stateTimer;
    Emote emote;
    float emoteTimer;
    char thought[64];
    float thoughtTimer;
    int friends[MAX_FRIENDS];
    int friendCount;
    int partner;
    int pet;
    float unhappyMinutes;
    float sickness;
    bool wheelchair;
    bool glasses;
    float workedToday;
    int visits;
    float lastPaid;
    unsigned id;
    int npc;                /* 0 resident, 1 raider, 2 tourist */
    float lane;             /* sidewalk offset */
    float sickDays;
    int grief;              /* minutes of grief remaining */
    int moodBonusTimer;
    float moodBonus;
} Citizen;

typedef struct {
    bool alive;
    int model;
    short path[MAX_PATH];
    int pathLen, pathPos;
    Vector3 pos;
    float yaw, speed;
    float t;
    bool service;           /* fire truck etc */
    int targetBuilding;
    float life;
} Vehicle;

typedef struct {
    bool alive;
    int model;
    int owner;              /* citizen idx or -1 for park animals */
    int home;               /* building (pet park) or -1 */
    Vector3 pos, goal;
    float yaw;
    float hop;
    float timer;
} Pet;

typedef enum { FX_COIN, FX_HEART, FX_STAR, FX_SMOKE, FX_SPARK, FX_SNOW, FX_TEXT, FX_DUST } FxType;

typedef struct {
    bool alive;
    FxType type;
    Vector3 pos, vel;
    float life, maxLife;
    float size;
    Color color;
    char text[24];
} Fx;

typedef struct {
    char text[128];
    float timer;
    int icon;               /* emote / icon id */
    Color color;
    int focusBuilding;
    int focusCitizen;
} Note;

typedef struct {
    float money;
    float day;              /* fractional days elapsed */
    int dayIndex;
    float minuteOfDay;
    int speed;              /* 0 pause, 1,2,3 */
    float taxRate;          /* 0..0.3 */
    float priceLevel;       /* 0.5..2 */
    float incomeToday, expensesToday;
    float incomeYesterday, expensesYesterday;
    float history[30];      /* money history (daily) */
    float popHistory[30];
    float happyHistory[30];
    int historyCount;
    int population;
    float avgHappiness;
    float rating;           /* town rating 0..100 */
    int jobsTotal, jobsFilled, housingTotal;
    int medals;             /* bitmask */
    int rank;
    int deaths, births, departures, arrivals;
    char townName[32];
    char flag[4];
    float eventTimer;
    bool halloween, festive;
    int nextCitizenId;
    float spawnTimer;
    unsigned rng;
} Economy;

/* ------------------------------------------------------------------ */
/* World tile                                                           */
/* ------------------------------------------------------------------ */
typedef struct {
    uint8_t terrain;
    uint8_t way;
    uint8_t wayMask;        /* connection bitmask for autotile */
    uint8_t variant;
    int16_t building;       /* -1 none */
    float height;           /* visual terrain offset (sand/water) */
    float beauty, pollution, noise, traffic;
    float coverage[6];      /* per service type */
    float litter;
    uint8_t decoLamp;       /* street lamp placed on this road tile */
} Tile;

/* ------------------------------------------------------------------ */
/* Global game state                                                    */
/* ------------------------------------------------------------------ */
typedef struct {
    Camera3D cam;
    Vector3 target;
    float yaw, pitch, dist;
    float targetYaw, targetDist;
    Vector2 dragStart;
    bool dragging;
} CameraRig;

typedef struct {
    ToolType tool;
    int buildDef;
    int rot;
    BuildCategory tab;
    int catalogPack;
    int catalogPage;
    int hoverX, hoverZ;
    bool hoverValid;
    bool dragging;
    int dragX, dragZ;
    int selectedBuilding;
    int selectedCitizen;
    bool showHelp, showStats, showMenu, showCitizens, showLog;
    bool overlay;           /* beauty/pollution overlay */
    int overlayType;
    bool mouseOverUI;
    float tooltipTimer;
    char tooltip[256];
    int terrainBrush;
} UiState;

typedef struct {
    bool shadows;
    bool postfx;
    bool showFps;
    bool hideUi; /* --no-ui: world only, no HUD or floating labels (screenshots) */
    float musicVol, sfxVol;
    bool autosave;
} Settings;

/* Town requests: short goals residents ask the mayor for (requests.c) */
typedef enum {
    REQ_NONE, REQ_NEED, REQ_HOMES, REQ_JOBS, REQ_THRILL, REQ_SERVICE, REQ_TREES, REQ_HAPPY,
    REQ_POP, REQ_TYPE_COUNT
} RequestType;

typedef struct {
    int type;               /* RequestType */
    int param;              /* need, service type ... */
    int start;              /* progress value when the request was made */
    int goal;               /* progress value that completes it */
    float minutesLeft;      /* game minutes until it expires */
    float duration;
    float reward;
    char asker[24];
    int askerIdx;
    char text[96];
    float cooldown;         /* game minutes until the next request */
    int completed, failed, streak;
    int jobless;            /* adults without work (refreshed hourly) */
    float flash;            /* UI: seconds of "done!" / "failed" banner */
    bool lastWon;
} Town;

/* Town policies: optional daily-cost programmes the mayor can enact (economy.c) */
typedef enum {
    POLICY_SWEEPERS,        /* street cleaning: litter fades fast, less is dropped */
    POLICY_WATCH,           /* neighbourhood watch: fewer raiders, more get caught */
    POLICY_TOURISM,         /* tourism campaign: twice as many tourists */
    POLICY_FESTIVALS,       /* community festivals: everyone a little happier */
    POLICY_CLEAN_AIR,       /* clean air act: factories pollute half, earn less */
    POLICY_COUNT
} PolicyId;

/* Housing demand (economy.c, citizens.c), saved since version 4. Homes hold up
 * to their capacity; babies may push a family past it, which makes it crowded. */
#define HOME_CROWD_EXTRA 2  /* residents a home can hold beyond its capacity */

typedef struct {
    float waiting;          /* would-be newcomers queued for a free home */
    int crowded;            /* homes over capacity (refreshed hourly) */
    int wantOwn;            /* adults in a crowded home who want their own place */
    int freeBeds;           /* empty places in homes that are not full */
    int nagDay;             /* day of the last "build more homes" notice */
} Housing;

typedef struct {
    ScreenId screen;
    Tile tiles[MAP_W][MAP_H];
    Building buildings[MAX_BUILDINGS];
    int buildingCount;
    Citizen citizens[MAX_CITIZENS];
    Vehicle vehicles[MAX_VEHICLES];
    Pet pets[MAX_PETS];
    Fx fx[MAX_FX];
    Note notes[MAX_NOTES];
    char log[MAX_LOG][128];
    int logCount;
    Economy eco;
    Town town;
    unsigned policies;      /* bitmask of enacted PolicyId (saved since version 3) */
    Housing housing;
    CameraRig rig;
    UiState ui;
    Settings settings;
    float time;             /* real seconds since start */
    float sunAngle;
    Season season;
    bool roadsDirty;
    int titleFlag;
    char titleName[32];
    bool requestQuit;
} Game;

extern Game G;

/* ------------------------------------------------------------------ */
/* Module interfaces                                                    */
/* ------------------------------------------------------------------ */

/* util.c */
unsigned RandU(void);
float    RandF(void);                     /* 0..1 */
float    RandRange(float a, float b);
int      RandInt(int a, int b);            /* inclusive */
void     SeedRand(unsigned s);
float    Approach(float v, float target, float delta);
float    Clamp01(float v);
float    AngleLerp(float a, float b, float t);
const char *FmtMoney(float v);

/* assets.c */
void     AssetsInit(void);
void     AssetsUnload(void);
int      ModelFind(const char *path);      /* register (lazy) and return id */
ModelEntry *ModelGet(int id);              /* loads on first use */
Texture2D TexGet(const char *path);        /* relative to assets/, cached */
Texture2D PreviewGet(const char *path);    /* "pack/name" -> preview png */
void     PlaySfx(SoundId id);
void     PlaySfxAt(SoundId id, Vector3 pos);
Font     UiFont(void);
Font     UiFontNarrow(void);
Shader   ShaderLit(void);
Shader   ShaderLitSkinned(void);
Shader   ShaderDepth(void);
Shader   ShaderDepthSkinned(void);
int      ModelAnimIndex(int modelId, const char *name);
const char *AssetPath(const char *rel);
/* full catalog of every 3D model, grouped by pack */
int      CatalogPackCount(void);
const char *CatalogPackName(int pack);
const char *CatalogPackTitle(int pack);
int      CatalogModelCount(int pack);
const char *CatalogModelPath(int pack, int idx);

/* defs.c */
extern BuildingDef DEFS[];
extern int DEF_COUNT;
void     DefsInit(void);
int      DefFind(const char *id);
int      DefCatalog(const char *modelPath);  /* get/create a decor def for a raw model */
const char *NeedName(NeedType n);
const char *TraitName(int t);
const char *TraitDesc(int t);
const char *CategoryName(BuildCategory c);

/* world.c */
void     WorldGenerate(unsigned seed);
bool     InBounds(int x, int z);
Tile    *TileAt(int x, int z);
bool     IsWalkable(int x, int z);
bool     IsDrivable(int x, int z);
Vector3  TileCenter(int x, int z);
void     WorldSetWay(int x, int z, WayType w);
void     WorldUpdateWayMasks(void);
bool     CanPlace(int def, int x, int z, int rot, char *reason, int reasonLen);
int      PlaceBuilding(int def, int x, int z, int rot, bool free);
void     RemoveBuilding(int idx, bool refund);
bool     Bulldoze(int x, int z);
void     FootprintSize(int def, int rot, int *w, int *h);
void     RecomputeEntrances(void);
void     WorldUpdateFields(void);
int      FindPath(int sx, int sz, int tx, int tz, short *out, int maxLen, bool drive);
int      BuildingAt(int x, int z);
Vector3  BuildingCenter(const Building *b);
Vector3  BuildingDoor(const Building *b);
int      CountBuildings(int def);
int      RoadEdgeTile(int *ox, int *oz);
float    TileHeight(int x, int z);

/* citizens.c */
void     CitizensUpdate(float dtMin, float dt);
void     CitizensResetClock(void);
int      CitizenSpawn(int home, bool arriving);
void     CitizenRemove(int idx, const char *reason);
void     CitizenThink(Citizen *c, const char *text, Emote e);
void     CitizensOnBuildingRemoved(int b);
int      CitizenModelCount(void);
int      CitizenModelId(int i);
const char *ActivityName(Activity a);
void     CitizenDrawAll(bool shadowPass);
void     CitizensHourly(void);
Vector3  CitizenHeadPos(const Citizen *c);

/* vehicles.c */
void     VehiclesUpdate(float dtMin, float dt);
void     VehiclesDraw(bool shadowPass);
int      VehicleDispatch(const char *model, int building);
void     PetsUpdate(float dtMin, float dt);
void     PetsDraw(bool shadowPass);
int      PetSpawn(int owner, int home, Vector3 pos);
void     PetsOnBuildingRemoved(int b);

/* economy.c */
void     EconomyInit(void);
void     EconomyUpdate(float dtMin);
void     EconomyNewDay(void);
void     Earn(float amount, Vector3 at, bool fx);
bool     Spend(float amount);
void     Notify(const char *text, int icon, Color c, int building, int citizen);
void     LogEvent(const char *fmt, ...);
int      TownRank(void);
const char *RankName(int r);
const char *SeasonName(Season s);
bool     IsNight(void);
const char *MedalName(int i);
const char *MedalDesc(int i);
float    DaylightFactor(void);
bool     PolicyOn(PolicyId p);
const char *PolicyName(PolicyId p);
const char *PolicyDesc(PolicyId p);
float    PolicyCost(PolicyId p);           /* per day, at the current population */
float    PoliciesDailyCost(void);

/* requests.c */
void     RequestsReset(void);
void     RequestsUpdate(float dtMin);
int      RequestProgress(void);
const char *RequestTitle(void);

/* render.c */
void     RenderInit(void);
void     RenderUnload(void);
void     RenderWorld(void);
void     RenderSkyOnly(int skyIndex, float yaw);
void     RenderBuildingGhost(int def, int x, int z, int rot, int variant, bool ok);
void     DrawModelLit(int modelId, Vector3 pos, float yawDeg, float scale, Color tint);
void     DrawModelLitMatrix(int modelId, Matrix m, Color tint);
void     SetEmissive(Vector3 e);
bool     IsShadowPass(void);
bool     RenderSphereVisible(Vector3 c, float r);

/* batch.c: merge static model instances into a few large meshes */
typedef struct {
    Model model;
    BoundingBox box;
    bool ready;
} BakedModel;
void     BakeBegin(void);
void     BakeAdd(const Model *model, Matrix xf);
bool     BakeEnd(BakedModel *out);
void     BakeDraw(const BakedModel *b, Shader shader);
void     BakeFree(BakedModel *b);
Ray      MouseRay(void);
bool     PickTile(int *x, int *z);

/* fx.c */
void     FxSpawn(FxType t, Vector3 pos, Vector3 vel, float life, float size, Color c);
void     FxText(Vector3 pos, const char *text, Color c);
void     FxUpdate(float dt);
void     FxDraw(void);
void     FxDraw2D(void);

/* camera.c */
void     CameraInit(void);
void     CameraUpdate(float dt);
void     CameraFocus(Vector3 p);

/* ui.c */
void     UiInit(void);
void     UiUpdate(void);
void     UiDraw(void);
void     UiDrawTitle(void);
void     UiUpdateTitle(void);
bool     UiWantsMouse(void);
void     UiOpenWindow(int w);
void     DrawNinePatchTex(Texture2D t, Rectangle dst, int border, Color tint);
Texture2D EmoteTex(Emote e);

/* build.c */
void     BuildUpdate(void);
void     BuildDrawPreview(void);
void     BuildResetRotation(void);
const char *BuildReason(void);

/* save.c */
bool     SaveGame(const char *path);
bool     LoadGame(const char *path);

/* game.c */
void     GameNew(const char *townName, const char *flag, unsigned seed);
void     GameBuildDemo(void);
void     GameUpdate(float dt);
void     GameDraw(void);

#endif
