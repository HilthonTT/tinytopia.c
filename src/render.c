/*
 * Renderer: shadow-mapped sun/moon lighting, point lights at night,
 * equirectangular skybox blending, terrain mesh, water, roads, buildings.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "rlgl.h"

#define SHADOW_SIZE 2048
#define MAX_LIGHTS  32

static RenderTexture2D s_shadow;
static bool s_shadowPass;
static Matrix s_lightVP;
static Model s_ground;
static bool s_groundReady;
static Model s_water;
static Shader s_waterShader;
static Model s_skyCube;
static Shader s_skyShader;
static Texture2D s_sky[5]; /* day, morning, night, space, alien */
static Vector3 s_emissive;
static int s_roadModel[16], s_roadRot[16];
static int s_pathModel[16], s_pathRot[16];
static int s_lampModel;
static int s_groundSeason = -1;
static int s_groundOverlay = -1;
static float s_overlayTimer;
static unsigned s_groundHash;

/* post-processing */
static RenderTexture2D s_hdr, s_ldr, s_bloomA, s_bloomB;
static int s_rtW, s_rtH;
static Shader s_bright, s_blur, s_composite, s_fxaa;
static bool s_postActive;
/* contact shadows & lamp bulbs */
static Texture2D s_blobTex;
static Model s_bulb;
#define MAX_BULBS 256
static Vector3 s_bulbPos[MAX_BULBS];
static Vector3 s_bulbCol[MAX_BULBS];
static int s_bulbCount;

/* raylib's GL loader exports its function pointers; we need one call that
 * rlgl doesn't wrap: enabling depth-compare mode for hardware shadow PCF. */
#if defined(_WIN32)
#define TT_GLAPI __stdcall
#else
#define TT_GLAPI
#endif
typedef void(TT_GLAPI* TTTexParamFn)(unsigned int, unsigned int, int);
extern TTTexParamFn glad_glTexParameteri;
#define TT_GL_TEXTURE_2D             0x0DE1
#define TT_GL_TEXTURE_COMPARE_MODE   0x884C
#define TT_GL_TEXTURE_COMPARE_FUNC   0x884D
#define TT_GL_COMPARE_REF_TO_TEXTURE 0x884E
#define TT_GL_LEQUAL                 0x0203
#define TT_GL_LINEAR                 0x2601
#define TT_GL_TEXTURE_MAG_FILTER     0x2800
#define TT_GL_TEXTURE_MIN_FILTER     0x2801

bool IsShadowPass(void) {
    return s_shadowPass;
}

/* ------------------------------------------------------------------ */
static RenderTexture2D LoadShadowmap(int w, int h) {
    RenderTexture2D t = {0};
    t.id = rlLoadFramebuffer();
    t.texture.width = w;
    t.texture.height = h;

    if (t.id > 0) {
        rlEnableFramebuffer(t.id);
        t.depth.id = rlLoadTextureDepth(w, h, false);
        t.depth.width = w;
        t.depth.height = h;
        t.depth.format = 19;
        t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);

        if (!rlFramebufferComplete(t.id)) {
            TraceLog(LOG_WARNING, "RENDER: shadow framebuffer incomplete");
        }

        rlDisableFramebuffer();
    }

    return t;
}

static RenderTexture2D LoadTarget(int w, int h, bool hdr, bool depth) {
    RenderTexture2D t = {0};
    t.id = rlLoadFramebuffer();

    if (t.id == 0) {
        return t;
    }

    rlEnableFramebuffer(t.id);
    int fmt = hdr ? PIXELFORMAT_UNCOMPRESSED_R16G16B16A16 : PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    t.texture.id = rlLoadTexture(NULL, w, h, fmt, 1);
    t.texture.width = w;
    t.texture.height = h;
    t.texture.format = fmt;
    t.texture.mipmaps = 1;
    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D,
                        0);
    if (depth) {
        t.depth.id = rlLoadTextureDepth(w, h, true);
        t.depth.width = w;
        t.depth.height = h;
        t.depth.format = 19;
        t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
    }

    if (!rlFramebufferComplete(t.id)) {
        TraceLog(LOG_WARNING, "RENDER: post target incomplete");
    }

    rlDisableFramebuffer();
    SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP);
    return t;
}

static void FreeTargets(void) {
    if (s_rtW == 0) {
        return;
    }

    UnloadRenderTexture(s_hdr);
    UnloadRenderTexture(s_ldr);
    UnloadRenderTexture(s_bloomA);
    UnloadRenderTexture(s_bloomB);
    s_rtW = s_rtH = 0;
}

static bool EnsureTargets(void) {
    int w = GetRenderWidth(), h = GetRenderHeight();

    if (w <= 0 || h <= 0) {
        return false; /* minimised: keep the old targets */
    }

    if (w == s_rtW && h == s_rtH) {
        return true;
    }

    FreeTargets();
    s_hdr = LoadTarget(w, h, true, true);
    s_ldr = LoadTarget(w, h, false, false);
    s_bloomA = LoadTarget(w / 4 > 0 ? w / 4 : 1, h / 4 > 0 ? h / 4 : 1, true, false);
    s_bloomB = LoadTarget(w / 4 > 0 ? w / 4 : 1, h / 4 > 0 ? h / 4 : 1, true, false);
    s_rtW = w;
    s_rtH = h;
    return true;
}

static Shader LoadPost(const char* fs) {
    return LoadShader(NULL, AssetPath(TextFormat("shaders/%s", fs)));
}

/* soft rounded-square blob used for contact shadows */
static Texture2D MakeBlobTexture(void) {
    const int n = 64;
    Image img = GenImageColor(n, n, BLANK);
    Color* px = (Color*)img.data;

    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float u = fabsf((x + 0.5f) / n * 2 - 1), v = fabsf((y + 0.5f) / n * 2 - 1);
            float r = powf(powf(u, 4) + powf(v, 4), 0.25f);
            float a = 1.0f - Clamp01((r - 0.45f) / 0.55f);
            a = a * a * (3 - 2 * a);
            px[y * n + x] = (Color){255, 255, 255, (unsigned char)(a * 255)};
        }
    }

    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}

static int RotMask(int m, int k) {
    int r = 0;

    for (int d = 0; d < 4; d++) {
        if (m & (1 << d)) {
            r |= 1 << (((d - k) % 4 + 4) % 4);
        }
    }

    return r;
}

static void BuildWayTable(int* models, int* rots, const int* baseMasks, const char** names, int n) {
    for (int m = 0; m < 16; m++) {
        models[m] = -1;
        rots[m] = 0;

        for (int b = 0; b < n && models[m] < 0; b++) {
            for (int k = 0; k < 4; k++) {
                if (RotMask(baseMasks[b], k) == m) {
                    models[m] = ModelFind(names[b]);
                    rots[m] = k;
                    break;
                }
            }
        }
    }
}

void RenderInit(void) {
    s_shadow = LoadShadowmap(SHADOW_SIZE, SHADOW_SIZE);

    if (s_shadow.depth.id && glad_glTexParameteri) {
        /* hardware 2x2 PCF: compare mode + linear filtering on the depth map */
        rlActiveTextureSlot(0);
        rlEnableTexture(s_shadow.depth.id);
        glad_glTexParameteri(TT_GL_TEXTURE_2D, TT_GL_TEXTURE_COMPARE_MODE,
                             TT_GL_COMPARE_REF_TO_TEXTURE);
        glad_glTexParameteri(TT_GL_TEXTURE_2D, TT_GL_TEXTURE_COMPARE_FUNC, TT_GL_LEQUAL);
        glad_glTexParameteri(TT_GL_TEXTURE_2D, TT_GL_TEXTURE_MIN_FILTER, TT_GL_LINEAR);
        glad_glTexParameteri(TT_GL_TEXTURE_2D, TT_GL_TEXTURE_MAG_FILTER, TT_GL_LINEAR);
        rlDisableTexture();
    }

    s_bright = LoadPost("bright.fs");
    s_blur = LoadPost("blur.fs");
    s_composite = LoadPost("composite.fs");
    s_fxaa = LoadPost("fxaa.fs");
    s_blobTex = MakeBlobTexture();
    s_bulb = LoadModelFromMesh(GenMeshSphere(0.04f, 6, 8));
    s_bulb.materials[0].shader = ShaderLit();
    Shader lits[2] = {ShaderLit(), ShaderLitSkinned()};

    for (int i = 0; i < 2; i++) {
        int slot = 10;
        SetShaderValue(lits[i], GetShaderLocation(lits[i], "shadowMap"), &slot, SHADER_UNIFORM_INT);
        float texel = 1.0f / SHADOW_SIZE;
        SetShaderValue(lits[i], GetShaderLocation(lits[i], "shadowTexel"), &texel,
                       SHADER_UNIFORM_FLOAT);
        Vector4 white = {1, 1, 1, 1};
        SetShaderValue(lits[i], GetShaderLocation(lits[i], "colDiffuse"), &white,
                       SHADER_UNIFORM_VEC4);
    }

    /* water */
    char* vs = LoadFileText(AssetPath("shaders/lit.vs"));
    char* fs = LoadFileText(AssetPath("shaders/water.fs"));
    s_waterShader = LoadShaderFromMemory(vs, fs);
    UnloadFileText(vs);
    UnloadFileText(fs);
    s_water = LoadModelFromMesh(GenMeshPlane(MAP_W + 260, MAP_H + 260, 8, 8));
    s_water.materials[0].shader = s_waterShader;

    /* sky */
    s_skyShader = LoadShader(AssetPath("shaders/sky.vs"), AssetPath("shaders/sky.fs"));
    s_skyCube = LoadModelFromMesh(GenMeshCube(2, 2, 2));
    s_skyCube.materials[0].shader = s_skyShader;
    const char* skies[5] = {"skyboxes/skybox-day.png", "skyboxes/skybox-morning.png",
                            "skyboxes/skybox-night.png", "skyboxes/skybox-space.png",
                            "skyboxes/skybox-alien.png"};
    for (int i = 0; i < 5; i++) {
        Image img = LoadImage(AssetPath(skies[i]));

        if (img.data && img.width > 2048) {
            ImageResize(&img, 2048, 1024);
        }

        s_sky[i] = img.data ? LoadTextureFromImage(img) : (Texture2D){0};

        if (img.data) {
            UnloadImage(img);
        }

        SetTextureFilter(s_sky[i], TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(s_sky[i], TEXTURE_WRAP_CLAMP);
    }

    int la = 1, lb = 2;
    SetShaderValue(s_skyShader, GetShaderLocation(s_skyShader, "skyB"), &lb, SHADER_UNIFORM_INT);
    (void)la;

    /* road & path autotile tables. Masks: N=1 E=2 S=4 W=8 */
    const int roadBase[] = {0xA, 0xC, 0xE, 0xF, 0x2, 0x0};
    const char* roadNames[] = {"roads/road-straight",  "roads/road-bend", "roads/road-intersection",
                               "roads/road-crossroad", "roads/road-end",  "roads/road-square"};
    BuildWayTable(s_roadModel, s_roadRot, roadBase, roadNames, 6);
    const int pathBase[] = {0x5, 0xC, 0xD, 0xF, 0x1, 0x0};
    const char* pathNames[] = {"coaster/path-straight", "coaster/path-corner",
                               "coaster/path-split",    "coaster/path-crossing",
                               "coaster/path-straight", "coaster/path-straight"};
    BuildWayTable(s_pathModel, s_pathRot, pathBase, pathNames, 6);
    s_lampModel = ModelFind("roads/light-square");
}

void RenderUnload(void) {
    FreeTargets();
    UnloadShader(s_bright);
    UnloadShader(s_blur);
    UnloadShader(s_composite);
    UnloadShader(s_fxaa);
    UnloadTexture(s_blobTex);
    UnloadModel(s_bulb);

    if (s_groundReady) {
        UnloadModel(s_ground);
    }

    UnloadModel(s_water);
    UnloadModel(s_skyCube);
    UnloadShader(s_waterShader);
    UnloadShader(s_skyShader);

    for (int i = 0; i < 5; i++) {
        UnloadTexture(s_sky[i]);
    }
    /* rlUnloadFramebuffer also deletes the attached depth texture */
    if (s_shadow.id) {
        rlUnloadFramebuffer(s_shadow.id);
    }
}

/* ------------------------------------------------------------------ */
/* Model drawing                                                        */
/* ------------------------------------------------------------------ */
void SetEmissive(Vector3 e) {
    s_emissive = e;
    SetShaderValue(ShaderLit(), GetShaderLocation(ShaderLit(), "emissive"), &e,
                   SHADER_UNIFORM_VEC3);
    SetShaderValue(ShaderLitSkinned(), GetShaderLocation(ShaderLitSkinned(), "emissive"), &e,
                   SHADER_UNIFORM_VEC3);
}

static void SwapShader(ModelEntry* e, bool depth) {
    Shader s = depth ? (e->skinned ? ShaderDepthSkinned() : ShaderDepth())
                     : (e->skinned ? ShaderLitSkinned() : ShaderLit());
    for (int m = 0; m < e->model.materialCount; m++) {
        e->model.materials[m].shader = s;
    }
}

void DrawModelLit(int modelId, Vector3 pos, float yawDeg, float scale, Color tint) {
    ModelEntry* e = ModelGet(modelId);

    if (!e) {
        return;
    }

    if (s_shadowPass) {
        SwapShader(e, true);
    }

    DrawModelEx(e->model, pos, (Vector3){0, 1, 0}, yawDeg, (Vector3){scale, scale, scale}, tint);

    if (s_shadowPass) {
        SwapShader(e, false);
    }
}

void DrawModelLitMatrix(int modelId, Matrix m, Color tint) {
    ModelEntry* e = ModelGet(modelId);

    if (!e) {
        return;
    }

    if (s_shadowPass) {
        SwapShader(e, true);
    }

    Matrix old = e->model.transform;
    e->model.transform = m;
    DrawModel(e->model, (Vector3){0, 0, 0}, 1.0f, tint);
    e->model.transform = old;

    if (s_shadowPass) {
        SwapShader(e, false);
    }
}

/* ------------------------------------------------------------------ */
/* Terrain                                                              */
/* ------------------------------------------------------------------ */
static Color GroundColor(int x, int z) {
    Tile* t = &G.tiles[x][z];
    float n = ((t->variant % 17) - 8) / 8.0f * 0.035f;
    Vector3 c;

    if (t->terrain == TERRAIN_WATER) {
        c = (Vector3){0.78f, 0.72f, 0.5f};
    } else if (t->terrain == TERRAIN_SAND) {
        c = G.season == SEASON_WINTER ? (Vector3){0.9f, 0.9f, 0.88f}
                                      : (Vector3){0.93f, 0.84f, 0.58f};
    } else {
        switch (G.season) {
            case SEASON_SPRING:
                c = (Vector3){0.50f, 0.70f, 0.40f};
                break;
            case SEASON_SUMMER:
                c = (Vector3){0.52f, 0.68f, 0.35f};
                break;
            case SEASON_AUTUMN:
                c = (Vector3){0.70f, 0.60f, 0.36f};
                break;
            default:
                c = (Vector3){0.90f, 0.93f, 0.97f};
                break;
        }

        if (t->litter > 0.5f) {
            c = Vector3Lerp(c, (Vector3){0.5f, 0.45f, 0.35f}, 0.3f);
        }
    }

    c.x += n;
    c.y += n;
    c.z += n;

    if (G.ui.overlay && t->terrain != TERRAIN_WATER) {
        float v = 0;
        Vector3 hi = {0.2f, 0.9f, 0.3f}, lo = {0.9f, 0.2f, 0.2f};

        switch (G.ui.overlayType) {
            case 0:
                v = Clamp01((t->beauty + 3) / 10.0f);
                break;
            case 1:
                v = 1 - Clamp01(t->pollution / 4.0f);
                break;
            case 2:
                v = t->coverage[SERVICE_FIRE];
                hi = (Vector3){1, 0.4f, 0.2f};
                lo = (Vector3){0.3f, 0.3f, 0.3f};
                break;
            case 3:
                v = t->coverage[SERVICE_HEALTH];
                hi = (Vector3){0.3f, 0.9f, 1};
                lo = (Vector3){0.3f, 0.3f, 0.3f};
                break;
            default:
                v = t->coverage[SERVICE_POLICE];
                hi = (Vector3){0.3f, 0.4f, 1};
                lo = (Vector3){0.3f, 0.3f, 0.3f};
                break;
        }

        c = Vector3Lerp(c, Vector3Lerp(lo, hi, v), 0.65f);
    }

    return (Color){(unsigned char)(Clamp01(c.x) * 255), (unsigned char)(Clamp01(c.y) * 255),
                   (unsigned char)(Clamp01(c.z) * 255), 255};
}

static float TileY(int x, int z) {
    if (!InBounds(x, z)) {
        return -0.9f;
    }

    return G.tiles[x][z].terrain == TERRAIN_WATER ? -0.38f : 0.0f;
}

static void RebuildGround(void) {
    if (s_groundReady) {
        UnloadModel(s_ground);
        s_groundReady = false;
    }

    int maxQuads = MAP_W * MAP_H * 5 + 4 * MAP_W;
    float* v = malloc(sizeof(float) * 3 * 4 * maxQuads);
    float* nrm = malloc(sizeof(float) * 3 * 4 * maxQuads);
    float* uv = calloc(2 * 4 * maxQuads, sizeof(float));
    unsigned char* col = malloc(4 * 4 * maxQuads);
    unsigned short* idx = NULL;
    int q = 0;
#define QUAD(ax, ay, az, bx, by, bz, cx, cy, cz, dx, dy, dz, nx, ny, nz, C) \
    do {                                                                    \
        float p_[12] = {ax, ay, az, bx, by, bz, cx, cy, cz, dx, dy, dz};    \
        memcpy(&v[q * 12], p_, sizeof(p_));                                 \
        for (int k_ = 0; k_ < 4; k_++) {                                    \
            nrm[q * 12 + k_ * 3] = nx;                                      \
            nrm[q * 12 + k_ * 3 + 1] = ny;                                  \
            nrm[q * 12 + k_ * 3 + 2] = nz;                                  \
            col[q * 16 + k_ * 4] = (C).r;                                   \
            col[q * 16 + k_ * 4 + 1] = (C).g;                               \
            col[q * 16 + k_ * 4 + 2] = (C).b;                               \
            col[q * 16 + k_ * 4 + 3] = 255;                                 \
        }                                                                   \
        q++;                                                                \
    } while (0)
    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            float y = TileY(x, z);
            Color c = GroundColor(x, z);
            QUAD(x, y, z, x, y, z + 1, x + 1, y, z + 1, x + 1, y, z, 0, 1, 0, c);

            /* side walls toward lower neighbours */
            Color sc = {(unsigned char)(c.r * 0.75f), (unsigned char)(c.g * 0.7f),
                        (unsigned char)(c.b * 0.6f), 255};
            if (G.tiles[x][z].terrain != TERRAIN_WATER) {
                sc = (Color){150, 115, 80, 255};
            }

            float yn;
            yn = TileY(x + 1, z);

            if (yn < y) {
                QUAD(x + 1, y, z, x + 1, y, z + 1, x + 1, yn, z + 1, x + 1, yn, z, 1, 0, 0, sc);
            }

            yn = TileY(x - 1, z);

            if (yn < y) {
                QUAD(x, y, z + 1, x, y, z, x, yn, z, x, yn, z + 1, -1, 0, 0, sc);
            }

            yn = TileY(x, z + 1);

            if (yn < y) {
                QUAD(x + 1, y, z + 1, x, y, z + 1, x, yn, z + 1, x + 1, yn, z + 1, 0, 0, 1, sc);
            }

            yn = TileY(x, z - 1);

            if (yn < y) {
                QUAD(x, y, z, x + 1, y, z, x + 1, yn, z, x, yn, z, 0, 0, -1, sc);
            }
        }
    }
#undef QUAD
    /* split into multiple meshes if > 65535 verts: we use 32-bit-safe chunking
   * via several meshes */
    int vertsPerMesh = 65532 / 4 * 4;
    int quadsPerMesh = vertsPerMesh / 4;
    int meshCount = (q + quadsPerMesh - 1) / quadsPerMesh;
    s_ground = LoadModelFromMesh(GenMeshCube(1, 1, 1));
    UnloadMesh(s_ground.meshes[0]);
    RL_FREE(s_ground.meshes);
    s_ground.meshes = RL_CALLOC(meshCount, sizeof(Mesh));
    s_ground.meshCount = meshCount;
    RL_FREE(s_ground.meshMaterial);
    s_ground.meshMaterial = RL_CALLOC(meshCount, sizeof(int));

    for (int m = 0; m < meshCount; m++) {
        int q0 = m * quadsPerMesh, qn = q - q0 < quadsPerMesh ? q - q0 : quadsPerMesh;
        Mesh mesh = {0};
        mesh.vertexCount = qn * 4;
        mesh.triangleCount = qn * 2;
        mesh.vertices = RL_MALLOC(sizeof(float) * 3 * mesh.vertexCount);
        mesh.normals = RL_MALLOC(sizeof(float) * 3 * mesh.vertexCount);
        mesh.texcoords = RL_CALLOC(2 * mesh.vertexCount, sizeof(float));
        mesh.colors = RL_MALLOC(4 * mesh.vertexCount);
        mesh.indices = RL_MALLOC(sizeof(unsigned short) * 6 * qn);
        memcpy(mesh.vertices, &v[q0 * 12], sizeof(float) * 12 * qn);
        memcpy(mesh.normals, &nrm[q0 * 12], sizeof(float) * 12 * qn);
        memcpy(mesh.colors, &col[q0 * 16], 16 * qn);

        for (int i = 0; i < qn; i++) {
            unsigned short b = (unsigned short)(i * 4);
            unsigned short tri[6] = {b, (unsigned short)(b + 1), (unsigned short)(b + 2),
                                     b, (unsigned short)(b + 2), (unsigned short)(b + 3)};
            memcpy(&mesh.indices[i * 6], tri, sizeof(tri));
        }

        UploadMesh(&mesh, false);
        s_ground.meshes[m] = mesh;
        s_ground.meshMaterial[m] = 0;
    }

    s_ground.materials[0].shader = ShaderLit();
    free(v);
    free(nrm);
    free(uv);
    free(col);
    (void)idx;
    s_groundReady = true;
}

static unsigned GroundHash(void) {
    unsigned h = 2166136261u;

    for (int x = 0; x < MAP_W; x++) {
        for (int z = 0; z < MAP_H; z++) {
            h = (h ^ G.tiles[x][z].terrain) * 16777619u;
            h = (h ^ (G.tiles[x][z].litter > 0.5f)) * 16777619u;
        }
    }

    return h;
}

/* ------------------------------------------------------------------ */
/* Lighting environment                                                 */
/* ------------------------------------------------------------------ */
typedef struct {
    Vector3 sunDir, sunColor, ambSky, ambGround, fog;
    float shadow, fogDensity;
    int skyA, skyB;
    float skyBlend;
    Vector3 skyTint;

    /* grading */
    float exposure, bloom, saturation, contrast, glow;
    Vector3 tintShadows, tintHighlights;
} Env;

static Vector3 V3Lerp(Vector3 a, Vector3 b, float t) {
    return Vector3Lerp(a, b, Clamp01(t));
}

static Vector3 Lin(float r, float g, float b) {
    return (Vector3){powf(r, 2.2f), powf(g, 2.2f), powf(b, 2.2f)};
}

/* All colours here are linear and may exceed 1 (HDR). */
static Env ComputeEnv(void) {
    Env e;
    float t = G.eco.minuteOfDay / MINUTES_PER_DAY;
    float hr = t * 24.0f;

    /* sun is up from 06:00 to 20:30 */
    float elev = (hr > 6.0f && hr < 20.5f) ? sinf(PI * (hr - 6.0f) / 14.5f) : -0.3f;
    float az = PI * (hr - 6.0f) / 14.5f + 0.5f;
    Vector3 sunPos = Vector3Normalize(
        (Vector3){cosf(az) * 0.85f, fmaxf(elev, 0.0f) * 0.95f + 0.16f, sinf(az) * 0.55f - 0.3f});
    Vector3 moonPos = Vector3Normalize((Vector3){-0.45f, 0.75f, 0.4f});
    float day = Clamp01(elev / 0.22f + 0.15f);

    if (elev <= 0) {
        day = 0;
    }

    float dusk = Clamp01(1.0f - elev / 0.55f) * (elev > 0 ? 1.0f : 0.0f);
    float golden = Clamp01(dusk * 1.25f);

    Vector3 daySun = Vector3Scale(Lin(1.0f, 0.94f, 0.82f), 2.35f);
    Vector3 duskSun = Vector3Scale(Lin(1.0f, 0.58f, 0.3f), 2.3f);
    Vector3 moon = Vector3Scale(Lin(0.62f, 0.7f, 0.9f), 0.3f);
    Vector3 dayAmbS = Vector3Scale(Lin(0.55f, 0.68f, 0.95f), 0.55f);
    Vector3 dayAmbG = Vector3Scale(Lin(0.55f, 0.5f, 0.4f), 0.32f);
    Vector3 duskAmbS = Vector3Scale(Lin(0.7f, 0.58f, 0.72f), 0.42f);
    Vector3 nightAmbS = Vector3Scale(Lin(0.45f, 0.52f, 0.72f), 0.13f);
    Vector3 nightAmbG = Vector3Scale(Lin(0.25f, 0.25f, 0.35f), 0.07f);

    if (day > 0.02f) {
        e.sunDir = Vector3Negate(sunPos);
        e.sunColor = V3Lerp(daySun, duskSun, golden);
        e.sunColor = Vector3Scale(e.sunColor, Clamp01(day * 1.3f));
        e.shadow = Clamp01(day * 1.6f) * 0.92f;
    } else {
        e.sunDir = Vector3Negate(moonPos);
        e.sunColor = moon;
        e.shadow = 0.6f;
    }

    if (G.ui.overlay) {
        e.shadow *= 0.3f;
    }

    e.ambSky = V3Lerp(nightAmbS, V3Lerp(dayAmbS, duskAmbS, golden), day);
    e.ambGround = V3Lerp(nightAmbG, dayAmbG, day);
    e.fog = V3Lerp(Lin(0.07f, 0.09f, 0.18f),
                   V3Lerp(Lin(0.70f, 0.82f, 0.95f), Lin(0.95f, 0.66f, 0.52f), golden), day);
    if (G.season == SEASON_WINTER) {
        e.ambSky = Vector3Add(e.ambSky, Vector3Scale(Lin(0.6f, 0.7f, 0.9f), 0.12f * day));
        e.fog = V3Lerp(e.fog, Lin(0.86f, 0.9f, 0.97f), 0.4f * day);
    }

    e.fogDensity = 0.0085f;

    /* grading: crisp midday, warm golden hour, cool blue night */
    e.exposure = 0.82f + (1.0f - day) * 0.4f;
    e.bloom = 0.12f + (1.0f - day) * 0.55f;
    e.saturation = (1.06f + golden * 0.1f) * (0.85f + 0.15f * day);
    e.contrast = 1.14f;
    e.glow = Clamp01(1.0f - DaylightFactor() * 1.4f);
    e.tintShadows = V3Lerp((Vector3){0.93f, 0.98f, 1.08f}, (Vector3){0.92f, 0.96f, 1.06f}, 1 - day);
    e.tintHighlights = V3Lerp((Vector3){1.03f, 1.0f, 0.96f}, (Vector3){1.1f, 0.97f, 0.86f}, golden);

    if (G.season == SEASON_WINTER) {
        e.tintHighlights = Vector3Multiply(e.tintHighlights, (Vector3){0.97f, 1.0f, 1.04f});
    }

    if (G.season == SEASON_AUTUMN) {
        e.tintHighlights = Vector3Multiply(e.tintHighlights, (Vector3){1.04f, 1.0f, 0.95f});
    }

    /* sky: 0 day, 1 morning, 2 night (4 = alien sky on Halloween nights) */
    float h = t * 24;
    int night = G.eco.halloween ? 4 : 2;

    if (h < 5) {
        e.skyA = night;
        e.skyB = night;
        e.skyBlend = 0;
    } else if (h < 7) {
        e.skyA = night;
        e.skyB = 1;
        e.skyBlend = (h - 5) / 2;
    } else if (h < 9) {
        e.skyA = 1;
        e.skyB = 0;
        e.skyBlend = (h - 7) / 2;
    } else if (h < 17.5f) {
        e.skyA = 0;
        e.skyB = 0;
        e.skyBlend = 0;
    } else if (h < 19.5f) {
        e.skyA = 0;
        e.skyB = 1;
        e.skyBlend = (h - 17.5f) / 2;
    } else if (h < 21) {
        e.skyA = 1;
        e.skyB = night;
        e.skyBlend = (h - 19.5f) / 1.5f;
    } else {
        e.skyA = night;
        e.skyB = night;
        e.skyBlend = 0;
    }

    e.skyTint = G.season == SEASON_WINTER ? (Vector3){0.95f, 0.98f, 1.05f} : (Vector3){1, 1, 1};
    return e;
}

static void ApplyEnv(Shader s, const Env* e) {
    SetShaderValue(s, GetShaderLocation(s, "sunDir"), &e->sunDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, GetShaderLocation(s, "sunColor"), &e->sunColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, GetShaderLocation(s, "ambientSky"), &e->ambSky, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, GetShaderLocation(s, "ambientGround"), &e->ambGround, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, GetShaderLocation(s, "fogColor"), &e->fog, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, GetShaderLocation(s, "fogDensity"), &e->fogDensity, SHADER_UNIFORM_FLOAT);
    SetShaderValue(s, GetShaderLocation(s, "viewPos"), &G.rig.cam.position, SHADER_UNIFORM_VEC3);
    float sh = G.settings.shadows ? e->shadow : 0.0f;
    SetShaderValue(s, GetShaderLocation(s, "shadowStrength"), &sh, SHADER_UNIFORM_FLOAT);
    SetShaderValueMatrix(s, GetShaderLocation(s, "lightVP"), s_lightVP);
    SetShaderValue(s, GetShaderLocation(s, "time"), &G.time, SHADER_UNIFORM_FLOAT);
    int post = s_postActive ? 1 : 0;
    SetShaderValue(s, GetShaderLocation(s, "postEnabled"), &post, SHADER_UNIFORM_INT);
    SetShaderValue(s, GetShaderLocation(s, "windowGlow"), &e->glow, SHADER_UNIFORM_FLOAT);
}

/* ------------------------------------------------------------------ */
/* Point lights                                                         */
/* ------------------------------------------------------------------ */
typedef struct {
    Vector3 p;
    float r;
    Vector3 c;
    float d;
} PL;

static int CmpPL(const void* a, const void* b) {
    float da = ((const PL*)a)->d, db = ((const PL*)b)->d;
    return da < db ? -1 : (da > db ? 1 : 0);
}

static void AddBulb(Vector3 p, Vector3 c) {
    if (s_bulbCount < MAX_BULBS) {
        s_bulbPos[s_bulbCount] = p;
        s_bulbCol[s_bulbCount] = c;
        s_bulbCount++;
    }
}

static void GatherLights(void) {
    static PL lights[1024];
    int n = 0;
    s_bulbCount = 0;
    float night = 1.0f - DaylightFactor();
    Vector3 cen = G.rig.target;
    float range = G.rig.dist * 1.3f + 8;

    for (int i = 0; i < G.buildingCount && n < 1000; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];
        Vector3 c = BuildingCenter(b);
        float dist = Vector3Distance(c, cen);

        if (dist > range) {
            continue;
        }

        if (b->onFire > 0) {
            float f = 0.8f + 0.4f * sinf(G.time * 17 + i) * sinf(G.time * 7);
            lights[n++] = (PL){{c.x, 0.8f, c.z}, 3.0f, {1.6f * f, 0.7f * f, 0.2f * f}, dist * 0.5f};
        }

        if (d->lightRadius > 0 && night > 0.05f && b->built >= 1) {
            Color lc = d->lightColor;
            float k = night * 0.9f;
            Vector3 col = {powf(lc.r / 255.0f, 2.2f) * k, powf(lc.g / 255.0f, 2.2f) * k,
                           powf(lc.b / 255.0f, 2.2f) * k};
            bool lamp = strcmp(d->id, "lamp") == 0;

            /* light spills out of the entrance side of buildings */
            Vector3 lp = {c.x, lamp ? 0.42f : 0.35f, c.z};

            if (!lamp && b->entX >= 0) {
                Vector3 door = BuildingDoor(b);
                lp.x = Lerp(c.x, door.x, 0.8f);
                lp.z = Lerp(c.z, door.z, 0.8f);
            }

            lights[n++] = (PL){lp, d->lightRadius, col, dist};

            if (lamp || strcmp(d->id, "hlantern") == 0 || strcmp(d->id, "pumpkin") == 0) {
                AddBulb((Vector3){c.x, lamp ? 0.43f : 0.2f, c.z}, col);
            }
        }
    }

    if (night > 0.05f) {
        int x0 = (int)fmaxf(0, cen.x - range), x1 = (int)fminf(MAP_W - 1, cen.x + range);
        int z0 = (int)fmaxf(0, cen.z - range), z1 = (int)fminf(MAP_H - 1, cen.z + range);

        for (int x = x0; x <= x1 && n < 1020; x++) {
            for (int z = z0; z <= z1 && n < 1020; z++) {
                if (G.tiles[x][z].decoLamp) {
                    /* matches the lamp placement in DrawWays: on the sidewalk, arm over the road */
                    bool ew = G.tiles[x][z].wayMask == 0xA;
                    Vector3 p = ew ? (Vector3){x + 0.5f, 0.52f, z + 0.5f - 0.3f}
                                   : (Vector3){x + 0.5f - 0.3f, 0.52f, z + 0.5f};
                    Vector3 col = {1.0f * night, 0.7f * night, 0.38f * night};
                    lights[n++] = (PL){p, 2.0f, col, Vector3Distance(p, cen)};
                    AddBulb(p, col);
                }
            }
        }
    }

    qsort(lights, n, sizeof(PL), CmpPL);
    int count = n < MAX_LIGHTS ? n : MAX_LIGHTS;
    Vector4 pr[MAX_LIGHTS];
    Vector3 lc[MAX_LIGHTS];

    for (int i = 0; i < count; i++) {
        pr[i] = (Vector4){lights[i].p.x, lights[i].p.y, lights[i].p.z, lights[i].r};
        lc[i] = lights[i].c;
    }

    Shader sh[2] = {ShaderLit(), ShaderLitSkinned()};

    for (int s = 0; s < 2; s++) {
        SetShaderValue(sh[s], GetShaderLocation(sh[s], "lightCount"), &count, SHADER_UNIFORM_INT);

        if (count > 0) {
            SetShaderValueV(sh[s], GetShaderLocation(sh[s], "lightPosRadius"), pr,
                            SHADER_UNIFORM_VEC4, count);
            SetShaderValueV(sh[s], GetShaderLocation(sh[s], "lightColor"), lc, SHADER_UNIFORM_VEC3,
                            count);
        }
    }
}

/* ------------------------------------------------------------------ */
/* World drawing                                                        */
/* ------------------------------------------------------------------ */
static bool InView(Vector3 p, float extra) {
    return Vector3Distance(p, G.rig.target) < G.rig.dist * 1.7f + 10 + extra;
}

static void DrawWays(bool shadow) {
    Vector3 cen = G.rig.target;
    float range = G.rig.dist * 1.7f + 10;
    int x0 = (int)fmaxf(0, cen.x - range), x1 = (int)fminf(MAP_W - 1, cen.x + range);
    int z0 = (int)fmaxf(0, cen.z - range), z1 = (int)fminf(MAP_H - 1, cen.z + range);

    for (int x = x0; x <= x1; x++) {
        for (int z = z0; z <= z1; z++) {
            Tile* t = &G.tiles[x][z];

            if (!t->way) {
                continue;
            }

            if (shadow && t->way == WAY_ROAD && !t->decoLamp) {
                continue;
            }

            int m = t->wayMask;
            Vector3 p = {x + 0.5f, 0.0f, z + 0.5f};

            if (t->way == WAY_ROAD) {
                if (!shadow) {
                    DrawModelLit(s_roadModel[m], p, s_roadRot[m] * 90.0f, 1.0f, WHITE);
                }

                if (t->decoLamp) {
                    bool ew = m == 0xA;
                    Vector3 lp =
                        ew ? (Vector3){p.x, 0, p.z - 0.42f} : (Vector3){p.x - 0.42f, 0, p.z};
                    DrawModelLit(s_lampModel, lp, ew ? 0.0f : 90.0f, 0.9f, WHITE);
                }
            } else {
                int pm = m;

                if (pm == 1 || pm == 4) {
                    pm = 5;
                }

                if (pm == 2 || pm == 8) {
                    pm = 10;
                }

                if (pm == 0) {
                    pm = 5;
                }

                DrawModelLit(s_pathModel[pm], p, s_pathRot[pm] * 90.0f, 1.0f, WHITE);
            }
        }
    }
}

static Vector3 LocalToWorld(const Building* b, float lx, float ly, float lz) {
    float a = b->rot * 90.0f * DEG2RAD;
    Vector3 c = BuildingCenter(b);
    return (Vector3){c.x + lx * cosf(a) + lz * sinf(a), ly, c.z - lx * sinf(a) + lz * cosf(a)};
}

static void PoseSkinned(ModelEntry* e, float t) {
    if (!e || !e->skinned || !e->anims || e->animCount <= 0) {
        return;
    }

    int ai = -1;

    for (int i = 0; i < e->animCount; i++) {
        if (strcmp(e->anims[i].name, "idle") == 0) {
            ai = i;
            break;
        }
    }

    if (ai < 0) {
        ai = 0;
    }

    ModelAnimation* a = &e->anims[ai];

    if (a->frameCount > 0) {
        UpdateModelAnimationBones(e->model, *a, (int)(t * 30) % a->frameCount);
    }
}

static void DrawRide(const Building* b, const BuildingDef* d, float growth) {
    if (d->ridePathCount < 2 || d->rideLength <= 0) {
        return;
    }

    float speed = d->rideSpeed * (b->visitors > 0 ? 1.0f : 0.35f);
    float head = fmodf(b->animT * speed, d->rideLength);

    for (int k = 0; k < d->rideCars; k++) {
        float s = fmodf(head - k * d->rideSpacing + d->rideLength * 4, d->rideLength);

        /* walk the polyline */
        Vector3 p = d->ridePath[0], dir = {0, 0, 1};
        float acc = 0;

        for (int i = 0; i < d->ridePathCount; i++) {
            Vector3 a = d->ridePath[i], c = d->ridePath[(i + 1) % d->ridePathCount];
            float l = Vector3Distance(a, c);

            if (acc + l >= s || i == d->ridePathCount - 1) {
                float f = l > 0 ? (s - acc) / l : 0;
                p = Vector3Lerp(a, c, Clamp01(f));
                dir = Vector3Normalize(Vector3Subtract(c, a));
                break;
            }

            acc += l;
        }

        float yaw = atan2f(dir.x, dir.z) + b->rot * 90.0f * DEG2RAD + d->rideYawOffset * DEG2RAD;
        float pitch = -asinf(Clamp(dir.y, -1, 1));
        Vector3 w = LocalToWorld(b, p.x, p.y * growth, p.z);
        int mid = d->rideModelIds[k == 0 ? 0 : (d->rideModelIds[k % 4] >= 0 ? k % 4 : 1)];

        if (mid < 0) {
            mid = d->rideModelIds[0];
        }

        float sc = d->rideScale;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateX(pitch)),
                                  MatrixRotateY(yaw));
        m = MatrixMultiply(m, MatrixTranslate(w.x, w.y, w.z));
        DrawModelLitMatrix(mid, m, WHITE);
    }
}

static void DrawBuildingImpl(const Building* b, int idx, bool shadow) {
    const BuildingDef* d = &DEFS[b->def];
    Vector3 c = BuildingCenter(b);
    float growth = b->built < 1 ? 0.15f + 0.85f * b->built : 1.0f;
    float yawB = b->rot * 90.0f;
    bool sel = !shadow && G.ui.selectedBuilding == idx;

    if (!shadow) {
        if (idx < 0) {
        } else if (sel) {
            SetEmissive((Vector3){0.18f, 0.16f, 0.05f});
        } else if (b->onFire > 0) {
            float f = 0.2f + 0.15f * sinf(G.time * 20 + idx);
            SetEmissive((Vector3){f, f * 0.35f, 0});
        } else if (b->built < 1) {
            SetEmissive((Vector3){0.05f, 0.08f, 0.12f});
        }
    }

    if (d->partCount == 0 && d->variantCount > 0) {
        int vi = b->variant % d->variantCount;

        if (vi < 0) {
            vi += d->variantCount;
        }

        int mid = d->variantIds[vi];

        if (d->winterModel && G.season == SEASON_WINTER) {
            mid = ModelFind(d->winterModel);
        }

        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(d->scale, d->scale * growth, d->scale),
                                                 MatrixRotateY(yawB * DEG2RAD)),
                                  MatrixTranslate(c.x, 0, c.z));
        if (strcmp(d->id, "windmill") == 0) {
            m = MatrixMultiply(
                MatrixMultiply(MatrixScale(d->scale, d->scale * growth, d->scale),
                               MatrixRotateY((yawB + sinf(G.time * 0.2f + idx) * 20) * DEG2RAD)),
                MatrixTranslate(c.x, 0, c.z));
        }

        DrawModelLitMatrix(mid, m, WHITE);
    }

    for (int i = 0; i < d->partCount; i++) {
        const Part* p = &d->parts[i];
        float yaw = yawB + p->rot;
        float ly = p->y + 0.004f + (i % 7) * 0.0015f; /* avoid z-fighting with the ground */
        Vector3 w = LocalToWorld(b, p->x, ly, p->z);
        ModelEntry* e = ModelGet(p->mid);

        if (!e) {
            continue;
        }

        if (e->skinned) {
            PoseSkinned(e, b->animT + i);
        }

        Matrix m;
        float s = p->scale;

        switch (p->anim) {
            case ANIM_SPIN:
                yaw += b->animT * p->animSpeed;
                break;
            case ANIM_BOB:
                w.y += sinf(b->animT * p->animSpeed + p->phase) * 0.06f + 0.04f;
                break;
            default:
                break;
        }

        if (p->anim == ANIM_SWAY) {
            float ang = sinf(b->animT * p->animSpeed * (b->visitors > 0 ? 1.0f : 0.4f)) *
                        (b->visitors > 0 ? 0.7f : 0.25f);
            float yr = yaw * DEG2RAD;
            Vector3 axis = {cosf(yr), 0, -sinf(yr)};
            float H = 0.9f;
            m = MatrixMultiply(MatrixScale(s, s * growth, s), MatrixRotateY(yr));
            m = MatrixMultiply(m, MatrixTranslate(0, -H + w.y, 0));
            m = MatrixMultiply(m, MatrixRotate(axis, ang));
            m = MatrixMultiply(m, MatrixTranslate(w.x, H, w.z));
        } else {
            m = MatrixMultiply(
                MatrixMultiply(MatrixScale(s, s * growth, s), MatrixRotateY(yaw * DEG2RAD)),
                MatrixTranslate(w.x, w.y * growth, w.z));
        }

        DrawModelLitMatrix(p->mid, m, WHITE);
    }

    if (d->ride != RIDE_NONE && d->ride != RIDE_PETS && b->built >= 1) {
        DrawRide(b, d, growth);
    }

    if (!shadow && idx >= 0 && (sel || b->onFire > 0 || b->built < 1)) {
        SetEmissive((Vector3){0, 0, 0});
    }

    /* construction scaffolding */
    if (!shadow && b->built < 1) {
        static int cone = -1, barrier = -1;

        if (cone < 0) {
            cone = ModelFind("roads/construction-cone");
            barrier = ModelFind("roads/construction-barrier");
        }

        DrawModelLit(cone, (Vector3){b->x + 0.15f, 0, b->z + 0.15f}, 0, 0.8f, WHITE);
        DrawModelLit(barrier, (Vector3){b->x + b->w - 0.25f, 0, b->z + b->h - 0.15f}, 0, 0.6f,
                     WHITE);
    }
}

static void DrawBuilding(int idx, bool shadow) {
    DrawBuildingImpl(&G.buildings[idx], idx, shadow);
}

void RenderBuildingGhost(int def, int x, int z, int rot, int variant, bool ok) {
    Building b = {0};
    b.alive = true;
    b.def = def;
    b.x = x;
    b.z = z;
    b.rot = rot & 3;
    b.variant = variant;
    FootprintSize(def, rot, &b.w, &b.h);
    b.built = 1;
    b.animT = G.time;
    b.entX = -1;
    SetEmissive(ok ? (Vector3){0.05f, 0.35f, 0.1f} : (Vector3){0.45f, 0.05f, 0.05f});
    DrawBuildingImpl(&b, -1, false);
    SetEmissive((Vector3){0, 0, 0});
}

static void DrawBuildings(bool shadow) {
    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        Vector3 c = BuildingCenter(b);

        if (!InView(c, b->w + b->h)) {
            continue;
        }

        if (shadow && Vector3Distance(c, G.rig.target) > G.rig.dist * 1.2f + 10) {
            continue;
        }

        DrawBuilding(i, shadow);
    }
}

static void DrawSceneGeometry(bool shadow) {
    DrawWays(shadow);
    DrawBuildings(shadow);
    CitizenDrawAll(shadow);
    VehiclesDraw(shadow);
    PetsDraw(shadow);
}

static void ShadowPass(const Env* env) {
    if (!G.settings.shadows || s_shadow.id == 0) {
        return;
    }

    Camera3D lc = {0};
    float span = G.rig.dist * 1.5f + 10;
    lc.target = G.rig.target;
    lc.position = Vector3Subtract(G.rig.target, Vector3Scale(env->sunDir, 60));
    lc.up = (Vector3){0, 1, 0};

    if (fabsf(env->sunDir.y) > 0.99f) {
        lc.up = (Vector3){0, 0, 1};
    }

    lc.fovy = span * 2;
    lc.projection = CAMERA_ORTHOGRAPHIC;
    s_shadowPass = true;
    BeginTextureMode(s_shadow);
    ClearBackground(WHITE);
    rlClearScreenBuffers();
    BeginMode3D(lc);
    Matrix view = rlGetMatrixModelview();
    Matrix proj = rlGetMatrixProjection();
    s_lightVP = MatrixMultiply(view, proj);
    DrawSceneGeometry(true);
    EndMode3D();
    EndTextureMode();
    s_shadowPass = false;
}

static void DrawSky(const Env* e) {
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    rlDisableDepthTest();
    int sa = 0, sb = 1;
    SetShaderValue(s_skyShader, GetShaderLocation(s_skyShader, "blend"), &e->skyBlend,
                   SHADER_UNIFORM_FLOAT);
    SetShaderValue(s_skyShader, GetShaderLocation(s_skyShader, "tint"), &e->skyTint,
                   SHADER_UNIFORM_VEC3);
    int post = s_postActive ? 1 : 0;
    SetShaderValue(s_skyShader, GetShaderLocation(s_skyShader, "postEnabled"), &post,
                   SHADER_UNIFORM_INT);
    s_skyCube.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = s_sky[e->skyA];

    /* bind second sky texture to slot 1 */
    rlActiveTextureSlot(1);
    rlEnableTexture(s_sky[e->skyB].id);
    SetShaderValue(s_skyShader, GetShaderLocation(s_skyShader, "skyB"), &sb, SHADER_UNIFORM_INT);
    SetShaderValue(s_skyShader, GetShaderLocation(s_skyShader, "skyA"), &sa, SHADER_UNIFORM_INT);
    rlActiveTextureSlot(0);
    DrawModel(s_skyCube, G.rig.cam.position, 1.0f, WHITE);
    rlActiveTextureSlot(1);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    rlEnableDepthTest();
}

void RenderSkyOnly(int skyIndex, float yaw) {
    s_postActive = false;
    Env e = {0};
    e.skyA = e.skyB = skyIndex;
    e.skyBlend = 0;
    e.skyTint = (Vector3){1, 1, 1};
    Camera3D cam = {.position = {0, 0, 0},
                    .target = {cosf(yaw), 0.15f, sinf(yaw)},
                    .up = {0, 1, 0},
                    .fovy = 60,
                    .projection = CAMERA_PERSPECTIVE};
    BeginMode3D(cam);
    Vector3 saved = G.rig.cam.position;
    G.rig.cam.position = (Vector3){0, 0, 0};
    DrawSky(&e);
    G.rig.cam.position = saved;
    EndMode3D();
}

/* Soft contact shadows on the ground under buildings, people and cars.
 * Drawn right after the terrain with depth test off so they only darken
 * the ground; everything drawn later covers them. */
static void BlobQuad(float x0, float z0, float x1, float z1, float alpha) {
    unsigned char a = (unsigned char)(Clamp01(alpha) * 255);
    rlColor4ub(0, 0, 0, a);
    rlTexCoord2f(0, 0);
    rlVertex3f(x0, 0.004f, z0);
    rlTexCoord2f(0, 1);
    rlVertex3f(x0, 0.004f, z1);
    rlTexCoord2f(1, 1);
    rlVertex3f(x1, 0.004f, z1);
    rlTexCoord2f(1, 0);
    rlVertex3f(x1, 0.004f, z0);
}

static void DrawContactShadows(void) {
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlDisableBackfaceCulling();
    rlSetTexture(s_blobTex.id);
    rlBegin(RL_QUADS);

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        Vector3 c = BuildingCenter(b);

        if (!InView(c, b->w + b->h)) {
            continue;
        }

        if (G.tiles[b->x][b->z].terrain == TERRAIN_WATER) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];

        if (d->kind == KIND_DECOR && d->w == 1 && d->h == 1) {
            float r = 0.36f * fminf(1.0f, d->scale * 1.6f + 0.2f);
            BlobQuad(c.x - r, c.z - r, c.x + r, c.z + r, 0.55f);
        } else {
            float m = 0.22f;
            BlobQuad(b->x - m, b->z - m, b->x + b->w + m, b->z + b->h + m, 0.7f);
        }
    }

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive || c->state == CS_HOME || c->state == CS_INSIDE) {
            continue;
        }

        if (!InView(c->pos, 0)) {
            continue;
        }

        float r = c->age < 16 ? 0.1f : 0.14f;
        BlobQuad(c->pos.x - r, c->pos.z - r, c->pos.x + r, c->pos.z + r, 0.55f);
    }

    for (int i = 0; i < MAX_VEHICLES; i++) {
        Vehicle* v = &G.vehicles[i];

        if (!v->alive || !InView(v->pos, 0)) {
            continue;
        }

        BlobQuad(v->pos.x - 0.3f, v->pos.z - 0.3f, v->pos.x + 0.3f, v->pos.z + 0.3f, 0.5f);
    }

    for (int i = 0; i < MAX_PETS; i++) {
        Pet* p = &G.pets[i];

        if (!p->alive || !InView(p->pos, 0)) {
            continue;
        }

        BlobQuad(p->pos.x - 0.09f, p->pos.z - 0.09f, p->pos.x + 0.09f, p->pos.z + 0.09f, 0.45f);
    }

    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlEnableDepthTest();
}

static void DrawBulbs(void) {
    for (int i = 0; i < s_bulbCount; i++) {
        SetEmissive(Vector3Scale(s_bulbCol[i], 1.6f));
        DrawModel(s_bulb, s_bulbPos[i], 1.0f, BLACK);
    }

    if (s_bulbCount) {
        SetEmissive((Vector3){0, 0, 0});
    }
}

static void PostPass(Shader sh, Texture2D src, RenderTexture2D dst) {
    BeginTextureMode(dst);
    BeginShaderMode(sh);
    DrawTexturePro(src, (Rectangle){0, 0, (float)src.width, -(float)src.height},
                   (Rectangle){0, 0, (float)dst.texture.width, (float)dst.texture.height},
                   (Vector2){0, 0}, 0, WHITE);
    EndShaderMode();
    EndTextureMode();
}

static void PostProcess(const Env* e) {
    float bw = (float)s_bloomA.texture.width, bh = (float)s_bloomA.texture.height;
    Vector2 texel = {1.0f / s_rtW, 1.0f / s_rtH};
    float threshold = 1.0f;
    SetShaderValue(s_bright, GetShaderLocation(s_bright, "texel"), &texel, SHADER_UNIFORM_VEC2);
    SetShaderValue(s_bright, GetShaderLocation(s_bright, "threshold"), &threshold,
                   SHADER_UNIFORM_FLOAT);
    PostPass(s_bright, s_hdr.texture, s_bloomA);
    int dirLoc = GetShaderLocation(s_blur, "direction");

    for (int i = 0; i < 2; i++) {
        Vector2 dx = {(1.0f + i) / bw, 0}, dy = {0, (1.0f + i) / bh};
        SetShaderValue(s_blur, dirLoc, &dx, SHADER_UNIFORM_VEC2);
        PostPass(s_blur, s_bloomA.texture, s_bloomB);
        SetShaderValue(s_blur, dirLoc, &dy, SHADER_UNIFORM_VEC2);
        PostPass(s_blur, s_bloomB.texture, s_bloomA);
    }

    Shader c = s_composite;
    SetShaderValue(c, GetShaderLocation(c, "exposure"), &e->exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(c, GetShaderLocation(c, "bloomStrength"), &e->bloom, SHADER_UNIFORM_FLOAT);
    SetShaderValue(c, GetShaderLocation(c, "saturation"), &e->saturation, SHADER_UNIFORM_FLOAT);
    SetShaderValue(c, GetShaderLocation(c, "contrast"), &e->contrast, SHADER_UNIFORM_FLOAT);
    SetShaderValue(c, GetShaderLocation(c, "tintShadows"), &e->tintShadows, SHADER_UNIFORM_VEC3);
    SetShaderValue(c, GetShaderLocation(c, "tintHighlights"), &e->tintHighlights,
                   SHADER_UNIFORM_VEC3);
    float vig = 0.55f;
    SetShaderValue(c, GetShaderLocation(c, "vignette"), &vig, SHADER_UNIFORM_FLOAT);
    BeginTextureMode(s_ldr);
    BeginShaderMode(c);
    SetShaderValueTexture(c, GetShaderLocation(c, "bloomTex"), s_bloomA.texture);
    DrawTexturePro(s_hdr.texture, (Rectangle){0, 0, (float)s_rtW, -(float)s_rtH},
                   (Rectangle){0, 0, (float)s_rtW, (float)s_rtH}, (Vector2){0, 0}, 0, WHITE);
    EndShaderMode();
    EndTextureMode();

    /* FXAA straight to the screen */
    SetShaderValue(s_fxaa, GetShaderLocation(s_fxaa, "texel"), &texel, SHADER_UNIFORM_VEC2);
    BeginShaderMode(s_fxaa);
    DrawTexturePro(s_ldr.texture, (Rectangle){0, 0, (float)s_rtW, -(float)s_rtH},
                   (Rectangle){0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()},
                   (Vector2){0, 0}, 0, WHITE);
    EndShaderMode();
}

static void DrawOverlays2D(void) {
    /* emotes above citizens */
    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive || c->emoteTimer <= 0 || c->emote == EMO_NONE) {
            continue;
        }

        if (c->state == CS_HOME || c->state == CS_INSIDE) {
            if (c->emote != EMO_SLEEP || c->target < 0 || !G.buildings[c->target].alive) {
                continue;
            }
        }

        Vector3 head = CitizenHeadPos(c);

        if (c->state == CS_HOME && c->target >= 0) {
            head = Vector3Add(BuildingCenter(&G.buildings[c->target]),
                              (Vector3){((int)c->id % 5 - 2) * 0.12f, 0.9f, 0});
        }

        if (Vector3Distance(head, G.rig.target) > G.rig.dist * 1.2f + 4) {
            continue;
        }

        Vector2 s = GetWorldToScreen(Vector3Add(head, (Vector3){0, 0.25f, 0}), G.rig.cam);
        Texture2D t = EmoteTex(c->emote);
        float sc = Clamp(18.0f / G.rig.dist, 0.45f, 1.1f);
        float bob = sinf(G.time * 4 + i) * 2;
        float a = Clamp01(c->emoteTimer * 2);
        DrawTextureEx(t, (Vector2){s.x - t.width * sc / 2, s.y - t.height * sc + bob}, 0, sc,
                      Fade(WHITE, a));
    }
    /* building status icons */
    Texture2D warn = TexGet("ui/pixel/Thick outline/tile_0077.png");
    Texture2D fire = TexGet("ui/mobile/icon_fire.png");
    Texture2D hammer = TexGet("ui/cursors/tool_hammer.png");

    for (int i = 0; i < G.buildingCount; i++) {
        Building* b = &G.buildings[i];

        if (!b->alive) {
            continue;
        }

        const BuildingDef* d = &DEFS[b->def];
        Vector3 c = BuildingCenter(b);

        if (!InView(c, 0)) {
            continue;
        }

        Texture2D t = {0};
        float sc = 1.6f;

        if (b->onFire > 0) {
            t = fire;
            sc = 0.5f + 0.06f * sinf(G.time * 10);
        } else if (b->built < 1) {
            t = hammer;
            sc = 0.8f;
        } else if (b->entX < 0 && d->kind != KIND_DECOR && d->kind != KIND_ENERGY) {
            t = warn;
        }

        if (t.id == 0) {
            continue;
        }

        Vector2 s = GetWorldToScreen(Vector3Add(c, (Vector3){0, 1.3f, 0}), G.rig.cam);
        DrawTextureEx(
            t,
            (Vector2){s.x - t.width * sc / 2, s.y - t.height * sc / 2 + sinf(G.time * 3 + i) * 3},
            0, sc, WHITE);
    }
}

void RenderWorld(void) {
    if (G.roadsDirty) {
        WorldUpdateWayMasks();
    }

    unsigned h = GroundHash();
    s_overlayTimer -= GetFrameTime();
    bool overlayRefresh = G.ui.overlay && s_overlayTimer <= 0;
    int overlayKey = G.ui.overlay ? G.ui.overlayType : -1;

    if (!s_groundReady || h != s_groundHash || s_groundSeason != (int)G.season ||
        s_groundOverlay != overlayKey || overlayRefresh) {
        RebuildGround();
        s_groundHash = h;
        s_groundSeason = G.season;
        s_groundOverlay = overlayKey;
        s_overlayTimer = 1.0f;
    }

    Env env = ComputeEnv();

    for (int i = 0; i < MAX_BUILDINGS && i < G.buildingCount; i++) {
        if (G.buildings[i].alive) {
            G.buildings[i].animT += GetFrameTime() * (G.eco.speed ? 1.0f : 0.0f);
        }
    }

    s_postActive = G.settings.postfx;

    if (s_postActive && !EnsureTargets()) {
        s_postActive = false;
    }

    if (s_postActive && (s_hdr.id == 0 || s_ldr.id == 0)) {
        s_postActive = false;
    }

    ShadowPass(&env);
    ApplyEnv(ShaderLit(), &env);
    ApplyEnv(ShaderLitSkinned(), &env);
    ApplyEnv(s_waterShader, &env);
    GatherLights();

    if (s_postActive) {
        BeginTextureMode(s_hdr);
    }

    ClearBackground(BLACK);
    BeginMode3D(G.rig.cam);
    DrawSky(&env);

    /* bind shadow map */
    rlActiveTextureSlot(10);
    rlEnableTexture(s_shadow.depth.id);
    rlActiveTextureSlot(0);

    DrawModel(s_ground, (Vector3){0, 0, 0}, 1.0f, WHITE);
    DrawContactShadows();
    DrawSceneGeometry(false);
    DrawBulbs();
    FxDraw();
    BuildDrawPreview();
    DrawModel(s_water, (Vector3){MAP_W / 2.0f, -0.12f, MAP_H / 2.0f}, 1.0f, WHITE);
    EndMode3D();
    rlActiveTextureSlot(10);
    rlDisableTexture();
    rlActiveTextureSlot(0);

    if (s_postActive) {
        EndTextureMode();
        PostProcess(&env);
    }

    /* --no-ui also hides the floating emotes, status icons and money pops */
    if (!G.settings.hideUi) {
        DrawOverlays2D();
        FxDraw2D();
    }
}

Ray MouseRay(void) {
    return GetScreenToWorldRay(GetMousePosition(), G.rig.cam);
}

bool PickTile(int* x, int* z) {
    Ray r = MouseRay();

    if (fabsf(r.direction.y) < 1e-4f) {
        return false;
    }

    float t = -r.position.y / r.direction.y;

    if (t < 0) {
        return false;
    }

    Vector3 p = Vector3Add(r.position, Vector3Scale(r.direction, t));
    *x = (int)floorf(p.x);
    *z = (int)floorf(p.z);
    return InBounds(*x, *z);
}
