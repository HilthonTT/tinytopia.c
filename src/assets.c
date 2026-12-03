#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "rlgl.h"

#define MAX_MODELS   2600
#define MAX_TEXTURES 512

static ModelEntry s_models[MAX_MODELS];
static int s_modelCount;

typedef struct {
    char path[128];
    Texture2D tex;
    bool ok;
} TexEntry;

static TexEntry s_tex[MAX_TEXTURES];
static int s_texCount;

static char s_base[512];
static Sound s_sfx[SFX_COUNT][3];
static int s_sfxVariants[SFX_COUNT];
static bool s_audio;
static Font s_font, s_fontNarrow;
static Shader s_lit, s_litSkinned, s_depth, s_depthSkinned;

/* ---------------- catalog of every model in every pack ------------- */
typedef struct {
    const char* dir;
    const char* title;
    char** names;
    int count;
} CatalogPack;

static CatalogPack s_packs[] = {
    {"suburban", "Suburban"},
    {"commercial", "Commercial"},
    {"industrial", "Industrial"},
    {"roads", "Roads"},
    {"cars", "Cars"},
    {"coaster", "Coaster Park"},
    {"pets", "Cube Pets"},
    {"factory", "Factory"},
    {"graveyard", "Graveyard"},
    {"holiday", "Holiday"},
    {"arcade", "Arcade"},
    {"arena", "Arena"},
    {"characters", "Characters"},
    {"dungeon", "Dungeon"},
    {"forest", "Forest"},
    {"skate", "Skate Park"},
    {"cave", "Cave"},
    {"space", "Space"},
    {"pirate", "Pirate"},
    {"platformer", "Platformer"},
};
#define PACK_COUNT ((int)(sizeof(s_packs) / sizeof(s_packs[0])))

static int CmpStr(const void* a, const void* b) {
    return strcmp(*(char* const*)a, *(char* const*)b);
}

static void ScanCatalog(void) {
    for (int p = 0; p < PACK_COUNT; p++) {
        FilePathList list =
            LoadDirectoryFilesEx(AssetPath(TextFormat("models/%s", s_packs[p].dir)), ".glb", false);
        s_packs[p].names = calloc(list.count + 1, sizeof(char*));
        s_packs[p].count = 0;

        for (unsigned i = 0; i < list.count; i++) {
            const char* n = GetFileNameWithoutExt(list.paths[i]);
            s_packs[p].names[s_packs[p].count++] = strdup(TextFormat("%s/%s", s_packs[p].dir, n));
        }

        qsort(s_packs[p].names, s_packs[p].count, sizeof(char*), CmpStr);
        UnloadDirectoryFiles(list);
    }
}

int CatalogPackCount(void) {
    return PACK_COUNT;
}

static bool PackValid(int p) {
    return p >= 0 && p < PACK_COUNT;
}

const char* CatalogPackName(int p) {
    return PackValid(p) ? s_packs[p].dir : "";
}

const char* CatalogPackTitle(int p) {
    return PackValid(p) ? s_packs[p].title : "";
}

int CatalogModelCount(int p) {
    return PackValid(p) ? s_packs[p].count : 0;
}

const char* CatalogModelPath(int p, int i) {
    return (PackValid(p) && i >= 0 && i < s_packs[p].count) ? s_packs[p].names[i] : "";
}

/* ---------------- paths ---------------- */
static void FindBase(void) {
    const char* cands[] = {"assets", "../assets", "../../assets", NULL};

    for (int i = 0; cands[i]; i++) {
        if (DirectoryExists(cands[i])) {
            snprintf(s_base, sizeof(s_base), "%s", cands[i]);
            return;
        }
    }

    const char* app = GetApplicationDirectory();
    const char* rel[] = {"assets", "../assets", "../../assets", NULL};

    for (int i = 0; rel[i]; i++) {
        const char* p = TextFormat("%s%s", app, rel[i]);

        if (DirectoryExists(p)) {
            snprintf(s_base, sizeof(s_base), "%s", p);
            return;
        }
    }

    snprintf(s_base, sizeof(s_base), "assets");
    TraceLog(LOG_WARNING, "ASSETS: could not find the assets folder, run scripts/import_assets.sh");
}

const char* AssetPath(const char* rel) {
    static char buf[8][640];
    static int idx = 0;
    idx = (idx + 1) % 8;
    snprintf(buf[idx], sizeof(buf[idx]), "%s/%s", s_base, rel);
    return buf[idx];
}

/* ---------------- shaders ---------------- */
static char* Inject(const char* src, const char* define) {
    const char* nl = strchr(src, '\n');
    size_t head = nl ? (size_t)(nl - src + 1) : 0;
    size_t len = strlen(src) + strlen(define) + 4;
    char* out = malloc(len);
    memcpy(out, src, head);
    out[head] = 0;
    strcat(out, define);
    strcat(out, src + head);
    return out;
}

static Shader LoadShaderVariant(const char* vsName, const char* fsName, bool skinned) {
    char* vs = LoadFileText(AssetPath(TextFormat("shaders/%s", vsName)));
    char* fs = LoadFileText(AssetPath(TextFormat("shaders/%s", fsName)));

    if (!vs || !fs) {
        TraceLog(LOG_WARNING, "SHADER: missing %s or %s, using default shader", vsName, fsName);
        UnloadFileText(vs);
        UnloadFileText(fs);
        return LoadShaderFromMemory(NULL, NULL);
    }

    char* vsrc = skinned ? Inject(vs, "#define SKINNED\n") : strdup(vs);
    Shader s = LoadShaderFromMemory(vsrc, fs);
    free(vsrc);
    UnloadFileText(vs);
    UnloadFileText(fs);
    s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(s, "matModel");
    s.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(s, "matNormal");

    if (skinned) {
        s.locs[SHADER_LOC_BONE_MATRICES] = GetShaderLocation(s, "boneMatrices");
        s.locs[SHADER_LOC_VERTEX_BONEIDS] = GetShaderLocationAttrib(s, "vertexBoneIds");
        s.locs[SHADER_LOC_VERTEX_BONEWEIGHTS] = GetShaderLocationAttrib(s, "vertexBoneWeights");
    }

    return s;
}

Shader ShaderLit(void) {
    return s_lit;
}

Shader ShaderLitSkinned(void) {
    return s_litSkinned;
}

Shader ShaderDepth(void) {
    return s_depth;
}

Shader ShaderDepthSkinned(void) {
    return s_depthSkinned;
}

/* ---------------- sounds ---------------- */
static void LoadSfx(SoundId id, const char* a, const char* b, const char* c) {
    const char* f[3] = {a, b, c};
    s_sfxVariants[id] = 0;

    for (int i = 0; i < 3; i++) {
        if (!f[i]) {
            continue;
        }

        const char* p = AssetPath(TextFormat("audio/%s", f[i]));

        if (!FileExists(p)) {
            continue;
        }

        s_sfx[id][s_sfxVariants[id]++] = LoadSound(p);
    }
}

void PlaySfx(SoundId id) {
    if (!s_audio || s_sfxVariants[id] == 0) {
        return;
    }

    Sound s = s_sfx[id][RandInt(0, s_sfxVariants[id] - 1)];
    SetSoundVolume(s, G.settings.sfxVol);

    /* vary short effects a little; never detune music jingles */
    bool jingle = id == SFX_MEDAL || id == SFX_FANFARE;
    SetSoundPitch(s, jingle ? 1.0f : RandRange(0.95f, 1.05f));
    PlaySound(s);
}

void PlaySfxAt(SoundId id, Vector3 pos) {
    if (!s_audio || s_sfxVariants[id] == 0) {
        return;
    }

    float d = Vector3Distance(pos, G.rig.target);
    float vol = Clamp01(1.0f - d / (G.rig.dist * 1.5f + 4.0f));

    if (vol < 0.05f) {
        return;
    }

    Sound s = s_sfx[id][RandInt(0, s_sfxVariants[id] - 1)];
    SetSoundVolume(s, G.settings.sfxVol * vol * 0.6f);
    SetSoundPitch(s, RandRange(0.9f, 1.1f));
    PlaySound(s);
}

Font UiFont(void) {
    return s_font;
}

Font UiFontNarrow(void) {
    return s_fontNarrow;
}

/*
 * The Kenney Future fonts report a much wider advance than the glyphs
 * (the Narrow cut shares the advances of the regular one), which makes
 * small UI text look letter-spaced and overflow its boxes. Clamp each
 * glyph's advance to its ink width plus a small, size-relative gap.
 */
static void TightenFont(Font* f, float gapRatio) {
    if (f->glyphs == NULL || f->recs == NULL || f->texture.id == GetFontDefault().texture.id) {
        return;
    }

    int gap = (int)(f->baseSize * gapRatio + 0.5f);

    for (int i = 0; i < f->glyphCount; i++) {
        int ink = f->glyphs[i].offsetX + (int)f->recs[i].width;

        if (f->glyphs[i].value == ' ' || ink <= 0) {
            continue;
        }

        if (f->glyphs[i].advanceX > ink + gap) {
            f->glyphs[i].advanceX = ink + gap;
        }
    }
}

/* Text is drawn well below the atlas size, so mipmaps keep it crisp. */
static void PrepareFontTexture(Font* f) {
    if (f->texture.id == GetFontDefault().texture.id) {
        return;
    }

    GenTextureMipmaps(&f->texture);
    SetTextureFilter(f->texture, TEXTURE_FILTER_TRILINEAR);
}

/* ---------------- init ---------------- */
void AssetsInit(void) {
    FindBase();
    TraceLog(LOG_INFO, "ASSETS: base folder '%s'", s_base);

    s_font = LoadFontEx(AssetPath("fonts/Kenney Future.ttf"), 48, NULL, 0);
    s_fontNarrow = LoadFontEx(AssetPath("fonts/Kenney Future Narrow.ttf"), 40, NULL, 0);

    if (s_font.texture.id == 0) {
        s_font = GetFontDefault();
    }

    if (s_fontNarrow.texture.id == 0) {
        s_fontNarrow = s_font;
    }

    TightenFont(&s_font, 0.12f);

    if (s_fontNarrow.glyphs != s_font.glyphs) {
        TightenFont(&s_fontNarrow, 0.10f);
    }

    PrepareFontTexture(&s_font);

    if (s_fontNarrow.texture.id != s_font.texture.id) {
        PrepareFontTexture(&s_fontNarrow);
    }

    s_lit = LoadShaderVariant("lit.vs", "lit.fs", false);
    s_litSkinned = LoadShaderVariant("lit.vs", "lit.fs", true);
    s_depth = LoadShaderVariant("depth.vs", "depth.fs", false);
    s_depthSkinned = LoadShaderVariant("depth.vs", "depth.fs", true);

    InitAudioDevice();
    s_audio = IsAudioDeviceReady();

    if (s_audio) {
        LoadSfx(SFX_CLICK, "interface/click_002.ogg", "interface/click_003.ogg", NULL);
        LoadSfx(SFX_HOVER, "ui/rollover2.ogg", NULL, NULL);
        LoadSfx(SFX_BUILD, "impact/impactWood_medium_000.ogg", "impact/impactPlank_medium_001.ogg",
                "impact/impactWood_medium_002.ogg");
        LoadSfx(SFX_ROAD, "impact/footstep_concrete_000.ogg", "impact/footstep_concrete_002.ogg",
                "impact/footstep_concrete_004.ogg");
        LoadSfx(SFX_DEMOLISH, "impact/impactWood_heavy_000.ogg", "impact/impactWood_heavy_002.ogg",
                "impact/impactPlank_medium_003.ogg");
        LoadSfx(SFX_ERROR, "interface/error_004.ogg", "interface/error_006.ogg", NULL);
        LoadSfx(SFX_CASH, "rpg/handleCoins.ogg", "rpg/handleCoins2.ogg", NULL);
        LoadSfx(SFX_OPEN, "rpg/bookOpen.ogg", "rpg/bookFlip1.ogg", NULL);
        LoadSfx(SFX_CLOSE, "rpg/bookClose.ogg", NULL, NULL);
        LoadSfx(SFX_MEDAL, "jingles/jingles_PIZZI01.ogg", "jingles/jingles_PIZZI03.ogg",
                "jingles/jingles_PIZZI07.ogg");
        LoadSfx(SFX_ALERT, "interface/question_004.ogg", "interface/bong_001.ogg", NULL);
        LoadSfx(SFX_POP, "uipack/tap-a.ogg", "uipack/tap-b.ogg", NULL);
        LoadSfx(SFX_SWITCH, "uipack/switch-a.ogg", "ui/switch7.ogg", "uipack/switch-b.ogg");
        LoadSfx(SFX_TICK, "uipack/click-a.ogg", "uipack/click-b.ogg", NULL);
        LoadSfx(SFX_GLASS, "interface/glass_002.ogg", "interface/glass_005.ogg", NULL);
        LoadSfx(SFX_DIG, "impact/footstep_grass_000.ogg", "impact/footstep_grass_002.ogg",
                "impact/footstep_grass_004.ogg");
        LoadSfx(SFX_FANFARE, "jingles/jingles_STEEL01.ogg", "jingles/jingles_STEEL02.ogg",
                "jingles/jingles_STEEL07.ogg");
    }

    ScanCatalog();
}

void AssetsUnload(void) {
    for (int i = 0; i < s_modelCount; i++) {
        if (!s_models[i].loaded) {
            continue;
        }

        if (s_models[i].anims) {
            UnloadModelAnimations(s_models[i].anims, s_models[i].animCount);
        }

        UnloadModel(s_models[i].model);
    }

    for (int i = 0; i < s_texCount; i++) {
        if (s_tex[i].ok) {
            UnloadTexture(s_tex[i].tex);
        }
    }

    if (s_audio) {
        for (int i = 0; i < SFX_COUNT; i++) {
            for (int k = 0; k < s_sfxVariants[i]; k++) {
                UnloadSound(s_sfx[i][k]);
            }
        }

        CloseAudioDevice();
    }

    UnloadShader(s_lit);
    UnloadShader(s_litSkinned);
    UnloadShader(s_depth);
    UnloadShader(s_depthSkinned);

    if (s_fontNarrow.texture.id != s_font.texture.id) {
        UnloadFont(s_fontNarrow);
    }

    UnloadFont(s_font); /* no-op for the default font */

    for (int p = 0; p < PACK_COUNT; p++) {
        for (int i = 0; i < s_packs[p].count; i++) {
            free(s_packs[p].names[i]);
        }

        free(s_packs[p].names);
        s_packs[p].names = NULL;
        s_packs[p].count = 0;
    }
}

/* ---------------- models ---------------- */
int ModelFind(const char* path) {
    for (int i = 0; i < s_modelCount; i++) {
        if (strcmp(s_models[i].path, path) == 0) {
            return i;
        }
    }

    if (s_modelCount >= MAX_MODELS) {
        TraceLog(LOG_WARNING, "MODEL: table full, cannot add %s", path);
        return -1;
    }

    ModelEntry* e = &s_models[s_modelCount];
    memset(e, 0, sizeof(*e));
    snprintf(e->path, sizeof(e->path), "%s", path);
    return s_modelCount++;
}

ModelEntry* ModelGet(int id) {
    if (id < 0 || id >= s_modelCount) {
        return NULL;
    }

    ModelEntry* e = &s_models[id];

    if (e->loaded || e->failed) {
        return e->loaded ? e : NULL;
    }

    const char* file = AssetPath(TextFormat("models/%s.glb", e->path));

    if (!FileExists(file)) {
        e->failed = true;
        TraceLog(LOG_WARNING, "MODEL: missing %s", file);
        return NULL;
    }

    e->model = LoadModel(file);

    if (e->model.meshCount == 0) {
        e->failed = true;
        return NULL;
    }

    e->bounds = GetModelBoundingBox(e->model);

    /* Mipmapped, anisotropic sampling: without it fine texture detail
     * (windows, signs) shimmers and crawls whenever the camera moves. */
    for (int m = 0; m < e->model.materialCount; m++) {
        Texture2D* t = &e->model.materials[m].maps[MATERIAL_MAP_DIFFUSE].texture;

        if (t->id > 0 && t->id != rlGetTextureIdDefault() && t->mipmaps <= 1) {
            GenTextureMipmaps(t);
            SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR);
            SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_8X);
        }
    }

    e->skinned = e->model.boneCount > 0;

    for (int m = 0; m < e->model.materialCount; m++) {
        e->model.materials[m].shader = e->skinned ? s_litSkinned : s_lit;
    }

    if (e->skinned) {
        e->anims = LoadModelAnimations(file, &e->animCount);

        if (e->anims && e->animCount > 0 && !IsModelAnimationValid(e->model, e->anims[0])) {
            UnloadModelAnimations(e->anims, e->animCount);
            e->anims = NULL;
            e->animCount = 0;
        }
    }

    e->loaded = true;
    return e;
}

int ModelAnimIndex(int modelId, const char* name) {
    ModelEntry* e = ModelGet(modelId);

    if (!e || !e->anims) {
        return -1;
    }

    for (int i = 0; i < e->animCount; i++) {
        if (strcmp(e->anims[i].name, name) == 0) {
            return i;
        }
    }

    return -1;
}

/* ---------------- textures ---------------- */
Texture2D TexGet(const char* path) {
    for (int i = 0; i < s_texCount; i++) {
        if (strcmp(s_tex[i].path, path) == 0) {
            return s_tex[i].tex;
        }
    }

    Texture2D t = {0};

    if (s_texCount >= MAX_TEXTURES) {
        return t;
    }

    TexEntry* e = &s_tex[s_texCount++];
    snprintf(e->path, sizeof(e->path), "%s", path);
    const char* full = AssetPath(path);

    if (FileExists(full)) {
        e->tex = LoadTexture(full);
        e->ok = e->tex.id != 0;

        if (e->ok) {
            SetTextureFilter(e->tex, (strstr(path, "pixel/") || strstr(path, "1bit/"))
                                         ? TEXTURE_FILTER_POINT
                                         : TEXTURE_FILTER_BILINEAR);
        }
    } else {
        TraceLog(LOG_WARNING, "TEXTURE: missing %s", full);
    }

    return e->tex;
}

Texture2D PreviewGet(const char* path) {
    return TexGet(TextFormat("previews/%s.png", path));
}
