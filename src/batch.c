/*
 * Static batching: many model instances that never move are merged into a
 * few big meshes (one material per texture), so a whole block of town draws
 * in a handful of draw calls instead of hundreds.
 *
 * Each vertex carries the world-space origin of the instance it came from in
 * texcoords2, so per-building effects in the lit shader (which windows are
 * lit at night) look the same as when the building is drawn on its own.
 */
#include <stdlib.h>
#include <string.h>

#include "game.h"

#define BAKE_MAX_VERTS 65535 /* raylib meshes use 16-bit indices */
#define BAKE_MAX_TEX   32

typedef struct {
    float *pos, *nrm, *uv, *uv2;
    unsigned char* col;
    unsigned short* idx;
    int verts, vertCap, indices, idxCap;
} Bucket;

typedef struct {
    unsigned int texId;
    Texture2D tex;
    Bucket open;
    Mesh* done;
    int doneCount, doneCap;
} TexGroup;

static TexGroup s_groups[BAKE_MAX_TEX];
static int s_groupCount;
static BoundingBox s_box;
static bool s_any;

static void* Grow(void* p, int* cap, int need, size_t elem) {
    if (need <= *cap) {
        return p;
    }

    int c = *cap ? *cap : 1024;

    while (c < need) {
        c *= 2;
    }

    *cap = c;
    return realloc(p, (size_t)c * elem);
}

static void FlushBucket(TexGroup* g) {
    Bucket* b = &g->open;

    if (b->verts == 0) {
        return;
    }

    Mesh m = {0};
    m.vertexCount = b->verts;
    m.triangleCount = b->indices / 3;
    m.vertices = RL_MALLOC(sizeof(float) * 3 * b->verts);
    m.normals = RL_MALLOC(sizeof(float) * 3 * b->verts);
    m.texcoords = RL_MALLOC(sizeof(float) * 2 * b->verts);
    m.texcoords2 = RL_MALLOC(sizeof(float) * 2 * b->verts);
    m.colors = RL_MALLOC(4 * b->verts);
    m.indices = RL_MALLOC(sizeof(unsigned short) * b->indices);
    memcpy(m.vertices, b->pos, sizeof(float) * 3 * b->verts);
    memcpy(m.normals, b->nrm, sizeof(float) * 3 * b->verts);
    memcpy(m.texcoords, b->uv, sizeof(float) * 2 * b->verts);
    memcpy(m.texcoords2, b->uv2, sizeof(float) * 2 * b->verts);
    memcpy(m.colors, b->col, 4 * b->verts);
    memcpy(m.indices, b->idx, sizeof(unsigned short) * b->indices);
    UploadMesh(&m, false);

    /* Only the GPU copy is drawn. DrawMesh() picks indexed drawing by
     * looking at the CPU index pointer, so the (small) index array stays. */
    RL_FREE(m.vertices);
    RL_FREE(m.normals);
    RL_FREE(m.texcoords);
    RL_FREE(m.texcoords2);
    RL_FREE(m.colors);
    m.vertices = m.normals = m.texcoords = m.texcoords2 = NULL;
    m.colors = NULL;

    g->done = Grow(g->done, &g->doneCap, g->doneCount + 1, sizeof(Mesh));
    g->done[g->doneCount++] = m;
    b->verts = b->indices = 0;
}

static TexGroup* GroupFor(Texture2D tex) {
    for (int i = 0; i < s_groupCount; i++) {
        if (s_groups[i].texId == tex.id) {
            return &s_groups[i];
        }
    }

    if (s_groupCount >= BAKE_MAX_TEX) {
        return NULL;
    }

    TexGroup* g = &s_groups[s_groupCount++];
    g->texId = tex.id;
    g->tex = tex;
    g->doneCount = 0;
    g->open.verts = g->open.indices = 0;
    return g;
}

void BakeBegin(void) {
    for (int i = 0; i < s_groupCount; i++) {
        s_groups[i].doneCount = 0;
        s_groups[i].open.verts = s_groups[i].open.indices = 0;
    }

    s_groupCount = 0;
    s_any = false;
    s_box = (BoundingBox){{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
}

void BakeAdd(const Model* model, Matrix xf) {
    Vector2 origin = {xf.m12, xf.m14}; /* what the lit shader calls objOrigin */
    Matrix nxf = MatrixTranspose(MatrixInvert(xf));

    for (int mi = 0; mi < model->meshCount; mi++) {
        const Mesh* src = &model->meshes[mi];
        const Material* mat = &model->materials[model->meshMaterial[mi]];
        int vc = src->vertexCount;
        int ic = src->indices ? src->triangleCount * 3 : vc;

        if (vc <= 0 || vc > BAKE_MAX_VERTS || !src->vertices) {
            continue;
        }

        TexGroup* g = GroupFor(mat->maps[MATERIAL_MAP_DIFFUSE].texture);

        if (!g) {
            continue;
        }

        Bucket* b = &g->open;

        if (b->verts + vc > BAKE_MAX_VERTS) {
            FlushBucket(g);
        }

        int need = b->verts + vc;
        int cap = b->vertCap;
        b->pos = Grow(b->pos, &cap, need, sizeof(float) * 3);
        cap = b->vertCap;
        b->nrm = Grow(b->nrm, &cap, need, sizeof(float) * 3);
        cap = b->vertCap;
        b->uv = Grow(b->uv, &cap, need, sizeof(float) * 2);
        cap = b->vertCap;
        b->uv2 = Grow(b->uv2, &cap, need, sizeof(float) * 2);
        cap = b->vertCap;
        b->col = Grow(b->col, &cap, need, 4);
        b->vertCap = cap;
        b->idx = Grow(b->idx, &b->idxCap, b->indices + ic, sizeof(unsigned short));

        Color mc = mat->maps[MATERIAL_MAP_DIFFUSE].color;
        int base = b->verts;

        for (int v = 0; v < vc; v++) {
            int o = base + v;
            Vector3 p = {src->vertices[v * 3], src->vertices[v * 3 + 1], src->vertices[v * 3 + 2]};
            p = Vector3Transform(p, xf);
            b->pos[o * 3] = p.x;
            b->pos[o * 3 + 1] = p.y;
            b->pos[o * 3 + 2] = p.z;
            s_box.min = Vector3Min(s_box.min, p);
            s_box.max = Vector3Max(s_box.max, p);

            Vector3 n = {0, 1, 0};

            if (src->normals) {
                n = (Vector3){src->normals[v * 3], src->normals[v * 3 + 1],
                              src->normals[v * 3 + 2]};
                n = Vector3Normalize((Vector3){nxf.m0 * n.x + nxf.m4 * n.y + nxf.m8 * n.z,
                                               nxf.m1 * n.x + nxf.m5 * n.y + nxf.m9 * n.z,
                                               nxf.m2 * n.x + nxf.m6 * n.y + nxf.m10 * n.z});
            }

            b->nrm[o * 3] = n.x;
            b->nrm[o * 3 + 1] = n.y;
            b->nrm[o * 3 + 2] = n.z;
            b->uv[o * 2] = src->texcoords ? src->texcoords[v * 2] : 0;
            b->uv[o * 2 + 1] = src->texcoords ? src->texcoords[v * 2 + 1] : 0;
            b->uv2[o * 2] = origin.x;
            b->uv2[o * 2 + 1] = origin.y;

            unsigned char vcol[4] = {255, 255, 255, 255};

            if (src->colors) {
                memcpy(vcol, &src->colors[v * 4], 4);
            }

            b->col[o * 4] = (unsigned char)(vcol[0] * mc.r / 255);
            b->col[o * 4 + 1] = (unsigned char)(vcol[1] * mc.g / 255);
            b->col[o * 4 + 2] = (unsigned char)(vcol[2] * mc.b / 255);
            b->col[o * 4 + 3] = (unsigned char)(vcol[3] * mc.a / 255);
        }

        for (int i = 0; i < ic; i++) {
            int k = src->indices ? src->indices[i] : i;
            b->idx[b->indices + i] = (unsigned short)(base + k);
        }

        b->verts += vc;
        b->indices += ic;
        s_any = true;
    }
}

bool BakeEnd(BakedModel* out) {
    memset(out, 0, sizeof(*out));

    if (!s_any) {
        return false;
    }

    int meshes = 0;

    for (int i = 0; i < s_groupCount; i++) {
        FlushBucket(&s_groups[i]);
        meshes += s_groups[i].doneCount;
    }

    Model* m = &out->model;
    m->transform = MatrixIdentity();
    m->meshCount = meshes;
    m->meshes = RL_CALLOC(meshes, sizeof(Mesh));
    m->meshMaterial = RL_CALLOC(meshes, sizeof(int));
    m->materialCount = s_groupCount;
    m->materials = RL_CALLOC(s_groupCount, sizeof(Material));
    int k = 0;

    for (int i = 0; i < s_groupCount; i++) {
        m->materials[i] = LoadMaterialDefault();
        m->materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = s_groups[i].tex;
        m->materials[i].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

        for (int j = 0; j < s_groups[i].doneCount; j++) {
            m->meshes[k] = s_groups[i].done[j];
            m->meshMaterial[k] = i;
            k++;
        }
    }

    out->box = s_box;
    out->ready = true;
    return true;
}

void BakeDraw(const BakedModel* b, Shader shader) {
    if (!b->ready) {
        return;
    }

    for (int i = 0; i < b->model.meshCount; i++) {
        Material mat = b->model.materials[b->model.meshMaterial[i]];
        mat.shader = shader;
        DrawMesh(b->model.meshes[i], mat, b->model.transform);
    }
}

void BakeFree(BakedModel* b) {
    if (b->ready) {
        /* UnloadModel keeps shared textures and shaders */
        UnloadModel(b->model);
    }

    memset(b, 0, sizeof(*b));
}
