/*
 * User interface: HUD, build menu, inspectors, notifications, minimap,
 * stats/medals, citizens list, help, settings and the title screen.
 * Uses the Kenney UI packs (ui-pack, rpg expansion, pixel adventure,
 * fantasy borders, game icons, emotes, medals, ranks, flags, board-game
 * info, mobile controls, input prompts and cursors).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"

static bool s_overNext;
static bool s_clickConsumed;
static RenderTexture2D s_minimap;
static float s_minimapTimer;
static int s_window; /* 0 none, 1 stats, 2 citizens, 3 log, 4 help, 5 menu */
static float s_citizenScroll;
static int s_flagIndex;
static bool s_followCitizen;
static const char* s_flagCodes[] = {"BE", "NL", "FR", "DE", "GB", "US", "CA", "JP", "BR",
                                    "IN", "ES", "IT", "SE", "NO", "MX", "KR", "AU", "NG",
                                    "KE", "EG", "AR", "PT", "PL", "IE", "CH", "AT", "DK",
                                    "FI", "ZA", "CN", "TR", "GR", "IS", "NZ", "CL", "CO"};
#define FLAG_COUNT ((int)(sizeof(s_flagCodes) / sizeof(s_flagCodes[0])))
static float s_titleT;
static bool s_editingName;

enum {
    W_NONE,
    W_STATS,
    W_CITIZENS,
    W_LOG,
    W_HELP,
    W_MENU,
    W_POLICIES
};

/* ------------------------------------------------------------------ */
/* Palette & helpers                                                    */
/* ------------------------------------------------------------------ */
#define COL_PANEL  (Color){28, 36, 58, 228}
#define COL_PANEL2 (Color){40, 52, 82, 235}
#define COL_BORDER (Color){236, 214, 160, 255}
#define COL_TEXT   (Color){245, 240, 228, 255}
#define COL_DIM    (Color){170, 178, 200, 255}
#define COL_GOOD   (Color){120, 220, 120, 255}
#define COL_BAD    (Color){240, 110, 90, 255}
#define COL_GOLD   (Color){255, 210, 90, 255}

static Vector2 Mouse(void) {
    return GetMousePosition();
}

/* While a modal window is open, the HUD underneath must not react to the mouse. */
static bool s_inputBlocked;

static bool Hover(Rectangle r) {
    return !s_inputBlocked && CheckCollisionPointRec(Mouse(), r);
}

static void Claim(Rectangle r) {
    if (Hover(r)) {
        s_overNext = true;
    }
}

static bool Clicked(Rectangle r) {
    if (s_clickConsumed) {
        return false;
    }

    if (Hover(r) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        s_clickConsumed = true;
        return true;
    }

    return false;
}

static void Text(const char* t, float x, float y, float size, Color c) {
    /* a drop shadow only helps light text; under dark ink (parchment) it looks smudged */
    if (c.r + c.g + c.b > 3 * 110) {
        DrawTextEx(UiFontNarrow(), t, (Vector2){x + 1, y + 1}, size, 1,
                   Fade(BLACK, 0.45f * c.a / 255.0f));
    }

    DrawTextEx(UiFontNarrow(), t, (Vector2){x, y}, size, 1, c);
}

static void TextBold(const char* t, float x, float y, float size, Color c) {
    DrawTextEx(UiFont(), t, (Vector2){x + 2, y + 2}, size, 1, Fade(BLACK, 0.5f));
    DrawTextEx(UiFont(), t, (Vector2){x, y}, size, 1, c);
}

static float TextW(const char* t, float size) {
    return MeasureTextEx(UiFontNarrow(), t, size, 1).x;
}

static float TextBoldW(const char* t, float size) {
    return MeasureTextEx(UiFont(), t, size, 1).x;
}

/* Copy `t` into `out`, shortening it with ".." so it fits in `maxW` pixels. */
static const char* FitText(char* out, size_t outSize, const char* t, float size, float maxW) {
    snprintf(out, outSize, "%s", t);

    if (TextW(out, size) <= maxW) {
        return out;
    }

    size_t len = strlen(out);

    while (len > 1) {
        len--;
        out[len] = 0;

        while (len > 0 && out[len - 1] == ' ') {
            out[--len] = 0;
        }

        if (len + 3 > outSize) {
            continue;
        }

        out[len] = out[len + 1] = '.';
        out[len + 2] = 0;

        if (TextW(out, size) <= maxW) {
            return out;
        }

        out[len] = 0;
    }

    return out;
}

static void SetTooltip(const char* t) {
    snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s", t);
    G.ui.tooltipTimer = 0.1f;
}

/* Word-wrap `t` inside `r` (drawn only when `draw` is set). Returns the height used. */
static float TextWrapEx(const char* t, Rectangle r, float size, Color c, bool draw) {
    char line[256];
    float y = r.y;
    const char* p = t;

    while (*p && y + size <= r.y + r.height + 1) {
        int n = 0, lastSpace = -1;

        while (p[n] && p[n] != '\n' && n < (int)sizeof line - 2) {
            memcpy(line, p, n + 1);
            line[n + 1] = 0;

            if (TextW(line, size) > r.width) {
                break;
            }

            if (p[n] == ' ') {
                lastSpace = n;
            }

            n++;
        }

        int take = (p[n] && p[n] != '\n' && lastSpace > 0) ? lastSpace : n;

        if (take == 0 && p[0] != '\n') {
            take = 1; /* a single glyph wider than the box: never loop forever */
        }

        memcpy(line, p, take);
        line[take] = 0;

        if (draw) {
            Text(line, r.x, y, size, c);
        }

        y += size + 4;
        p += take;

        while (*p == ' ' || *p == '\n') {
            p++;
        }
    }

    return y - r.y;
}

static float TextWrap(const char* t, Rectangle r, float size, Color c) {
    return TextWrapEx(t, r, size, c, true);
}

static float TextWrapHeight(const char* t, float width, float size) {
    return TextWrapEx(t, (Rectangle){0, 0, width, 100000}, size, BLANK, false);
}

void DrawNinePatchTex(Texture2D t, Rectangle dst, int border, Color tint) {
    if (t.id == 0) {
        DrawRectangleRec(dst, tint);
        return;
    }

    NPatchInfo n = {(Rectangle){0, 0, (float)t.width, (float)t.height},
                    border,
                    border,
                    border,
                    border,
                    NPATCH_NINE_PATCH};
    DrawTextureNPatch(t, n, dst, (Vector2){0, 0}, 0, tint);
}

/* Fantasy-border panel with a dark fill */
static void Panel(Rectangle r) {
    Claim(r);
    DrawRectangleRounded((Rectangle){r.x + 4, r.y + 6, r.width, r.height}, 0.08f, 6,
                         Fade(BLACK, 0.25f));
    DrawRectangleRounded((Rectangle){r.x + 3, r.y + 3, r.width - 6, r.height - 6}, 0.06f, 6,
                         COL_PANEL);
    DrawNinePatchTex(TexGet("ui/borders/Border/panel-border-010.png"), r, 16, COL_BORDER);
}

/* RPG parchment panel */
static void Parchment(Rectangle r) {
    Claim(r);
    DrawNinePatchTex(TexGet("ui/rpg/panel_beige.png"), r, 12, WHITE);
}

static bool Button(Rectangle r, const char* label, Texture2D icon, bool active, const char* tip) {
    Claim(r);
    bool hov = Hover(r);
    bool down = hov && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const char* style = active ? "ui/uipack/Yellow/Default/button_rectangle_depth_flat.png"
                               : (hov ? "ui/uipack/Blue/Default/button_rectangle_depth_flat.png"
                                      : "ui/uipack/Grey/Default/button_rectangle_depth_flat.png");
    Rectangle d = r;

    if (down) {
        d.y += 2;
    }

    DrawNinePatchTex(TexGet(style), d, 12, WHITE);

    /* The texture has a 4px "depth" lip at the bottom: centre content above it. */
    float faceH = d.height - 4;
    Color tc = active ? (Color){70, 50, 10, 255} : (hov ? WHITE : (Color){60, 60, 70, 255});
    bool hasLabel = label && label[0];
    float iconSize = icon.id ? fminf(faceH - 16, 26) : 0;
    float fs = fminf(20, faceH * 0.46f);
    float gap = icon.id && hasLabel ? 8 : 0;
    char fitted[64] = "";

    if (hasLabel) {
        FitText(fitted, sizeof fitted, label, fs, d.width - 20 - iconSize - gap);
    }

    float contentW = iconSize + gap + (hasLabel ? TextW(fitted, fs) : 0);
    float x = d.x + d.width / 2 - contentW / 2;

    if (icon.id) {
        float s = iconSize / (float)fmaxf(icon.width, icon.height);
        DrawTextureEx(
            icon,
            (Vector2){x + iconSize / 2 - icon.width * s / 2, d.y + faceH / 2 - icon.height * s / 2},
            0, s, tc);
        x += iconSize + gap;
    }

    if (hasLabel) {
        DrawTextEx(UiFontNarrow(), fitted, (Vector2){x, d.y + faceH / 2 - fs / 2}, fs, 1, tc);
    }

    if (hov && tip) {
        SetTooltip(tip);
    }

    if (Clicked(r)) {
        PlaySfx(SFX_CLICK);
        return true;
    }

    return false;
}

static bool IconButtonEx(Rectangle r, Texture2D icon, bool active, const char* tip, bool tintIcon) {
    Claim(r);
    bool hov = Hover(r);
    const char* style = active ? "ui/uipack/Yellow/Default/button_square_depth_flat.png"
                               : (hov ? "ui/uipack/Blue/Default/button_square_depth_flat.png"
                                      : "ui/uipack/Grey/Default/button_square_depth_flat.png");
    Rectangle d = r;

    if (hov && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        d.y += 2;
    }

    DrawNinePatchTex(TexGet(style), d, 10, WHITE);

    if (icon.id) {
        float s = fminf((d.width - 12) / (float)icon.width, (d.height - 14) / (float)icon.height);
        Color tint = active ? (Color){90, 60, 10, 255} : (hov ? WHITE : (Color){70, 74, 90, 255});

        if (!tintIcon) {
            tint = WHITE;
        }

        DrawTextureEx(icon,
                      (Vector2){d.x + d.width / 2 - icon.width * s / 2,
                                d.y + (d.height - 4) / 2 - icon.height * s / 2},
                      0, s, tint);
    }

    if (hov && tip) {
        SetTooltip(tip);
    }

    if (Clicked(r)) {
        PlaySfx(SFX_CLICK);
        return true;
    }

    return false;
}

static bool IconButton(Rectangle r, Texture2D icon, bool active, const char* tip) {
    return IconButtonEx(r, icon, active, tip, true);
}

static bool IconButtonColor(Rectangle r, Texture2D icon, bool active, const char* tip) {
    return IconButtonEx(r, icon, active, tip, false);
}

/* ---- parchment-themed widgets (RPG expansion), used on the inspector panels ---- */

/* Wide RPG button. `dark` picks the brown style (primary action), otherwise beige. */
static bool ParchButton(Rectangle r, const char* label, Texture2D icon, bool dark,
                        const char* tip) {
    Claim(r);
    bool hov = Hover(r);
    bool down = hov && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const char* tex =
        dark ? (down ? "ui/rpg/buttonLong_brown_pressed.png" : "ui/rpg/buttonLong_brown.png")
             : (down ? "ui/rpg/buttonLong_beige_pressed.png" : "ui/rpg/buttonLong_beige.png");
    /* the pressed sprite is 4px shorter: keep the bottom edge fixed */
    Rectangle d = r;

    if (down) {
        d.y += 4;
        d.height -= 4;
    }

    DrawNinePatchTex(TexGet(tex), d, 12, hov && !down ? (Color){255, 248, 235, 255} : WHITE);

    Color tc = dark ? (Color){255, 240, 215, 255} : (Color){90, 60, 35, 255};
    float faceH = d.height - (down ? 0 : 4);
    float fs = fminf(18, faceH * 0.44f), iconSize = icon.id ? fminf(faceH - 16, 22) : 0;
    float gap = icon.id ? 8 : 0;
    char fitted[48];
    FitText(fitted, sizeof fitted, label, fs, d.width - 20 - iconSize - gap);
    float cw = iconSize + gap + TextW(fitted, fs);
    float x = d.x + d.width / 2 - cw / 2;

    if (icon.id) {
        float s = iconSize / fmaxf(icon.width, icon.height);
        DrawTextureEx(
            icon,
            (Vector2){x + iconSize / 2 - icon.width * s / 2, d.y + faceH / 2 - icon.height * s / 2},
            0, s, tc);
        x += iconSize + gap;
    }

    DrawTextEx(UiFontNarrow(), fitted, (Vector2){x, d.y + faceH / 2 - fs / 2}, fs, 1, tc);

    if (hov && tip) {
        SetTooltip(tip);
    }

    if (Clicked(r)) {
        PlaySfx(SFX_CLICK);
        return true;
    }

    return false;
}

/* Small square RPG button with an icon; `active` shows the brown (toggled) style. */
static bool ParchIconButton(Rectangle r, Texture2D icon, bool active, const char* tip) {
    Claim(r);
    bool hov = Hover(r);
    bool down = hov && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const char* tex =
        active ? (down ? "ui/rpg/buttonSquare_brown_pressed.png" : "ui/rpg/buttonSquare_brown.png")
               : (down ? "ui/rpg/buttonSquare_beige_pressed.png" : "ui/rpg/buttonSquare_beige.png");
    Rectangle d = r;

    if (down) {
        d.y += 4;
        d.height -= 4;
    }

    DrawNinePatchTex(TexGet(tex), d, 10, hov && !down ? (Color){255, 248, 235, 255} : WHITE);

    if (icon.id) {
        float faceH = d.height - (down ? 0 : 4);
        float size = fminf(d.width, faceH) - 14;
        float s = size / fmaxf(icon.width, icon.height);
        Color tint = active ? (Color){255, 240, 215, 255} : (Color){100, 68, 40, 255};
        DrawTextureEx(icon,
                      (Vector2){d.x + d.width / 2 - icon.width * s / 2,
                                d.y + faceH / 2 - icon.height * s / 2},
                      0, s, tint);
    }

    if (hov && tip) {
        SetTooltip(tip);
    }

    if (Clicked(r)) {
        PlaySfx(SFX_CLICK);
        return true;
    }

    return false;
}

/* RPG-pack progress bar */
/* 3-slice drawing that scales the end caps with the destination (raylib's NPatch keeps
 * them at source size, which breaks small or large targets). `cap` is in source pixels. */
static void Draw3SliceH(Texture2D t, float cap, Rectangle d, Color tint) {
    float s = d.height / t.height, cw = fminf(cap * s, d.width / 2);
    float sw = (float)t.width, sh = (float)t.height;
    DrawTexturePro(t, (Rectangle){0, 0, cap, sh}, (Rectangle){d.x, d.y, cw, d.height}, (Vector2){0},
                   0, tint);
    DrawTexturePro(t, (Rectangle){cap, 0, sw - 2 * cap, sh},
                   (Rectangle){d.x + cw, d.y, d.width - 2 * cw, d.height}, (Vector2){0}, 0, tint);
    DrawTexturePro(t, (Rectangle){sw - cap, 0, cap, sh},
                   (Rectangle){d.x + d.width - cw, d.y, cw, d.height}, (Vector2){0}, 0, tint);
}

static void Draw3SliceV(Texture2D t, float cap, Rectangle d, Color tint) {
    float s = d.width / t.width, ch = fminf(cap * s, d.height / 2);
    float sw = (float)t.width, sh = (float)t.height;
    DrawTexturePro(t, (Rectangle){0, 0, sw, cap}, (Rectangle){d.x, d.y, d.width, ch}, (Vector2){0},
                   0, tint);
    DrawTexturePro(t, (Rectangle){0, cap, sw, sh - 2 * cap},
                   (Rectangle){d.x, d.y + ch, d.width, d.height - 2 * ch}, (Vector2){0}, 0, tint);
    DrawTexturePro(t, (Rectangle){0, sh - cap, sw, cap},
                   (Rectangle){d.x, d.y + d.height - ch, d.width, ch}, (Vector2){0}, 0, tint);
}

/* The Adventure pack's progress pills are vertical; rotate them once into horizontal ones. */
static Texture2D PillTex(const char* name) {
    static struct {
        char name[32];
        Texture2D tex;
    } cache[8];

    static int count;

    for (int i = 0; i < count; i++) {
        if (strcmp(cache[i].name, name) == 0) {
            return cache[i].tex;
        }
    }

    Texture2D t = {0};
    Image img = LoadImage(AssetPath(TextFormat("ui/adventure/progress_%s.png", name)));

    if (img.data) {
        ImageRotateCCW(&img);
        t = LoadTextureFromImage(img);
        SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
        UnloadImage(img);
    }

    if (count < 8) {
        snprintf(cache[count].name, sizeof cache[count].name, "%s", name);
        cache[count++].tex = t;
    }

    return t;
}

/* Rounded "pill" progress bar from UI Pack Adventure. `color` is Green, Yellow, Red or Blue. */
static void Bar(Rectangle r, float v, const char* color) {
    v = Clamp01(v);
    const char* name = strcmp(color, "Green") == 0  ? "green"
                       : strcmp(color, "Red") == 0  ? "red"
                       : strcmp(color, "Blue") == 0 ? "blue"
                                                    : "white";
    Texture2D back = PillTex("transparent"), fill = PillTex(name);

    /* the pack has no yellow pill: tint the white one */
    Color tint = strcmp(name, "white") == 0 ? (Color){255, 196, 60, 255} : WHITE;

    if (!back.id || !fill.id) {
        DrawRectangleRounded(r, 1.0f, 8, Fade(BLACK, 0.3f));
        DrawRectangleRounded((Rectangle){r.x, r.y, r.width * v, r.height}, 1.0f, 8, GREEN);
        return;
    }

    float cap = back.height / 2.0f; /* round ends: caps are half the pill's thickness */
    DrawRectangleRounded(r, 1.0f, 8, Fade((Color){60, 40, 25, 255}, 0.22f));
    Draw3SliceH(back, cap, r, WHITE);

    float fw = r.width * v;

    if (fw < r.height) {
        if (v <= 0.005f) {
            return;
        }

        fw = r.height; /* a tiny value still shows as a round dot */
    }

    Draw3SliceH(fill, fill.height / 2.0f, (Rectangle){r.x, r.y, fw, r.height}, tint);
}

static const char* NeedBarColor(float v) {
    return v > 60 ? "Green" : (v > 30 ? "Yellow" : "Red");
}

Texture2D EmoteTex(Emote e) {
    static const char* n[EMO_COUNT] = {
        "emote__",      "emote_faceHappy",   "emote_faceSad",  "emote_faceAngry", "emote_heart",
        "emote_hearts", "emote_heartBroken", "emote_sleeps",   "emote_cash",      "emote_music",
        "emote_drop",   "emote_exclamation", "emote_question", "emote_star",      "emote_stars",
        "emote_cloud",  "emote_idea",        "emote_laugh",    "emote_anger",     "emote_dots3",
        "emote_alert",  "emote_swirl"};
    return TexGet(TextFormat("ui/emotes/%s.png", n[e < 0 || e >= EMO_COUNT ? 0 : e]));
}

static Texture2D Icon(const char* name) {
    return TexGet(TextFormat("ui/icons/%s.png", name));
}

static Texture2D FlagTex(const char* code) {
    return TexGet(TextFormat("ui/flags/%s.png", code));
}

static Emote MoodEmote(float h) {
    return h > 75 ? EMO_HAPPY : (h > 45 ? EMO_LAUGH : (h > 25 ? EMO_SAD : EMO_ANGRY));
}

static Texture2D RankTex(int r) {
    static const char* ranks[6] = {"Bronze/rank013", "Bronze/rank014", "Silver/rank016",
                                   "Silver/rank019", "Gold/rank058",   "Gold/rank065"};
    return TexGet(TextFormat("ui/ranks/%s.png", ranks[r < 0 ? 0 : (r > 5 ? 5 : r)]));
}

bool UiWantsMouse(void) {
    return G.ui.mouseOverUI;
}

void UiOpenWindow(int w) {
    s_window = w;
}

void UiInit(void) {
    s_minimap = LoadRenderTexture(MAP_W * 3, MAP_H * 3);
    G.ui.selectedBuilding = G.ui.selectedCitizen = -1;
    G.ui.buildDef = -1;
    snprintf(G.titleName, sizeof(G.titleName), "Tinytopia");
    s_flagIndex = 0;
}

/* ------------------------------------------------------------------ */
/* Top bar                                                              */
/* ------------------------------------------------------------------ */
#define TOPBAR_H 60

/* One "icon + big value + small caption" group of the top bar. */
typedef struct {
    Texture2D icon;
    float iconH;
    Color iconTint;
    const char* big;
    Color bigColor;
    const char* small;
    Color smallColor;
    float width;
} StatBlock;

/* compact: 0 = full, 1 = no icon, 2 = no icon and caption no wider than the value */
static float StatBlockWidth(StatBlock* b, int compact) {
    float iconW = b->icon.id && compact == 0 ? b->icon.width * (b->iconH / b->icon.height) + 10 : 0;
    float bigW = TextW(b->big, 22), smallW = TextW(b->small, 14);

    if (compact == 2) {
        smallW = fminf(smallW, bigW + 16);
    }

    b->width = iconW + fmaxf(bigW, smallW);
    return b->width;
}

static void DrawStatBlock(const StatBlock* b, float x, float midY, int compact) {
    float iconW = 0;

    if (b->icon.id && compact == 0) {
        float s = b->iconH / b->icon.height;
        iconW = b->icon.width * s + 10;
        DrawTextureEx(b->icon, (Vector2){x, midY - b->iconH / 2}, 0, s, b->iconTint);
    }

    float tx = x + iconW;
    char cap[48];
    Text(b->big, tx, midY - 21, 22, b->bigColor);
    Text(FitText(cap, sizeof cap, b->small, 14, b->width - iconW), tx, midY + 5, 14, b->smallColor);
}

static void TopBar(void) {
    int W = GetScreenWidth();
    Rectangle bar = {6, 6, (float)W - 12, TOPBAR_H};
    Panel(bar);
    float midY = bar.y + bar.height / 2;
    float btn = 38, btnGap = 6, btnY = midY - btn / 2 - 1;

    /* right side buttons, laid out first so they never get pushed off-screen */
    struct {
        const char* icon;
        int win;
        const char* tip;
    } rb[] = {
        {"gear", W_MENU, "Menu (Esc)"},
        {"question", W_HELP, "Help & controls (F1)"},
        {"menuList", W_LOG, "Event log (L)"},
        {"multiplayer", W_CITIZENS, "Citizens (C)"},
        {"leaderboardsComplex", W_STATS, "Town stats, budget & medals (Tab)"},
        {"menuGrid", W_POLICIES, "Town policies (P)"},
    };

    float rx = bar.x + bar.width - 16 - btn;

    for (int i = 0; i < (int)(sizeof rb / sizeof rb[0]); i++) {
        if (IconButton((Rectangle){rx, btnY, btn, btn}, Icon(rb[i].icon), s_window == rb[i].win,
                       rb[i].tip)) {
            s_window = s_window == rb[i].win ? W_NONE : rb[i].win;
            PlaySfx(s_window ? SFX_OPEN : SFX_CLOSE);
        }

        rx -= btn + btnGap;
    }

    static const char* ovNames[] = {"Beauty", "Pollution", "Fire cover", "Health cover",
                                    "Police cover"};
    if (IconButton((Rectangle){rx, btnY, btn, btn}, Icon("contrast"), G.ui.overlay,
                   "Data overlay (O): beauty, pollution, services")) {
        if (!G.ui.overlay) {
            G.ui.overlay = true;
            G.ui.overlayType = 0;
        } else if (++G.ui.overlayType > 4) {
            G.ui.overlay = false;
        }
    }

    float rightEdge = rx - 14;

    /* speed buttons sit just left of the menu buttons */
    const char* icons[4] = {"pause", "right", "fastForward", "next"};
    const char* tips[4] = {"Pause (Space)", "Normal speed (1)", "Fast (2)", "Fastest (3)"};
    float speedW = 4 * btn + 3 * 4;
    float sx = rightEdge - speedW;
    DrawRectangleRounded((Rectangle){sx - 5, btnY - 4, speedW + 10, btn + 8}, 0.35f, 6,
                         Fade(BLACK, 0.28f));

    for (int i = 0; i < 4; i++) {
        if (IconButton((Rectangle){sx + i * (btn + 4), btnY, btn, btn}, Icon(icons[i]),
                       G.eco.speed == i, tips[i])) {
            G.eco.speed = i;
        }
    }

    rightEdge = sx - 10;

    /* town name, flag and rank */
    float x = bar.x + 16;
    Texture2D flag = FlagTex(G.eco.flag);

    if (flag.id) {
        float fs = 34.0f / flag.height;
        DrawTextureEx(flag, (Vector2){x, midY - 17}, 0, fs, WHITE);
        x += flag.width * fs + 10;
    }

    char name[48];
    FitText(name, sizeof name, G.eco.townName, 20, 190);
    TextBold(name, x, midY - 22, 20, COL_GOLD);
    float nameW = TextBoldW(name, 20);
    Texture2D rk = RankTex(TownRank());
    float rkS = 22.0f / (rk.height ? rk.height : 22);
    DrawTextureEx(rk, (Vector2){x + nameW + 6, midY - 23}, 0, rkS, WHITE);
    Text(RankName(TownRank()), x, midY + 5, 14, COL_DIM);
    x += fmaxf(nameW + 6 + rk.width * rkS, TextW(RankName(TownRank()), 14)) + 12;

    /* stat groups share the space between the name and the speed buttons */
    float net = G.eco.incomeYesterday - G.eco.expensesYesterday;
    int freeHomes = G.housing.freeBeds;
    int waiting = (int)G.housing.waiting + G.housing.wantOwn;
    char money[32], netStr[40], popStr[16], homes[48], happy[16], rating[24], clock[16], day[32];
    snprintf(money, sizeof money, "%s", FmtMoney(G.eco.money));
    snprintf(netStr, sizeof netStr, "%s%s/day", net >= 0 ? "+" : "", FmtMoney(net));
    snprintf(popStr, sizeof popStr, "%d", G.eco.population);

    Color homesCol = COL_DIM;

    if (freeHomes <= 0 && waiting > 0) {
        /* demand the player can act on: build homes */
        snprintf(homes, sizeof homes, "%d waiting for homes", waiting);
        homesCol = COL_GOLD;
    } else if (G.town.jobless > 0) {
        snprintf(homes, sizeof homes, "%d homes, %d jobless", freeHomes > 0 ? freeHomes : 0,
                 G.town.jobless);
    } else {
        snprintf(homes, sizeof homes, "%d free homes", freeHomes > 0 ? freeHomes : 0);
    }

    snprintf(happy, sizeof happy, "%d%%", (int)G.eco.avgHappiness);
    snprintf(rating, sizeof rating, "Rating %d", (int)G.eco.rating);
    snprintf(clock, sizeof clock, "%02d:%02d", (int)(G.eco.minuteOfDay / 60),
             (int)fmodf(G.eco.minuteOfDay, 60));
    snprintf(day, sizeof day, "Day %d  %s", G.eco.dayIndex + 1, SeasonName(G.season));
    StatBlock blocks[4] = {
        {TexGet("ui/mobile/icon_money.png"), 30, COL_GOLD, money,
         G.eco.money < 0 ? COL_BAD : COL_TEXT, netStr, net >= 0 ? COL_GOOD : COL_BAD},
        {TexGet("ui/boardgame/players.png"), 32, WHITE, popStr, COL_TEXT, homes, homesCol},
        {EmoteTex(MoodEmote(G.eco.avgHappiness)), 34, WHITE, happy,
         G.eco.avgHappiness > 60 ? COL_GOOD : (G.eco.avgHappiness > 35 ? COL_GOLD : COL_BAD),
         rating, COL_DIM},
        {TexGet("ui/boardgame/duration.png"), 32, WHITE, clock,
         IsNight() ? (Color){160, 180, 255, 255} : COL_TEXT, day, COL_DIM},
    };

    /* use the most detailed layout that fits */
    int compact = 0;
    float total = 0;

    for (; compact <= 2; compact++) {
        total = 0;

        for (int i = 0; i < 4; i++) {
            total += StatBlockWidth(&blocks[i], compact);
        }

        if (total + 3 * 12 <= rightEdge - x) {
            break;
        }
    }

    if (compact > 2) {
        compact = 2;
    }

    float gap = Clamp((rightEdge - x - total) / 4, 10, 48);

    for (int i = 0; i < 4; i++) {
        if (x + blocks[i].width > rightEdge) {
            break; /* tiny window: drop what doesn't fit instead of overlapping */
        }

        DrawLineEx((Vector2){x - gap / 2, bar.y + 14},
                   (Vector2){x - gap / 2, bar.y + bar.height - 14}, 1, Fade(COL_BORDER, 0.22f));
        DrawStatBlock(&blocks[i], x, midY, compact);
        Rectangle hr = {x, bar.y, blocks[i].width, bar.height};

        if (i == 0 && Hover(hr)) {
            char tip[128];
            snprintf(tip, sizeof tip, "Treasury. Today: +%s income, ", FmtMoney(G.eco.incomeToday));
            snprintf(tip + strlen(tip), sizeof tip - strlen(tip), "-%s spent.",
                     FmtMoney(G.eco.expensesToday));
            SetTooltip(tip);
        }

        x += blocks[i].width + gap;
    }

    /* small badge under the bar naming the active overlay */
    if (G.ui.overlay) {
        const char* ov = TextFormat("Overlay: %s", ovNames[G.ui.overlayType]);
        float w = TextW(ov, 15) + 24;
        Rectangle pr = {bar.x + bar.width - w - 10, bar.y + bar.height + 6, w, 28};
        DrawRectangleRounded(pr, 0.4f, 6, (Color){20, 24, 38, 230});
        DrawRectangleRoundedLinesEx(pr, 0.4f, 6, 1.5f, COL_BORDER);
        Text(ov, pr.x + 12, pr.y + 7, 15, COL_GOLD);
    }
}

/* ------------------------------------------------------------------ */
/* Build toolbar                                                        */
/* ------------------------------------------------------------------ */
static void SelectTool(ToolType t, int def) {
    G.ui.tool = t;
    G.ui.buildDef = def;
    G.ui.selectedBuilding = -1;
    BuildResetRotation();
    PlaySfx(SFX_SWITCH);
}

static void DefTooltip(int di) {
    const BuildingDef* d = &DEFS[di];
    char buf[256];
    int n = snprintf(buf, sizeof buf, "%s - %s\n%s\n", d->name, FmtMoney((float)d->cost),
                     d->desc ? d->desc : "");
    if (d->capacity && d->kind == KIND_HOME) {
        n += snprintf(buf + n, sizeof buf - n, "Homes: %d  ", d->capacity);
    } else if (d->capacity) {
        n += snprintf(buf + n, sizeof buf - n, "Visitors: %d  ", d->capacity);
    }

    if (d->jobs) {
        n += snprintf(buf + n, sizeof buf - n, "Jobs: %d  ", d->jobs);
    }

    if (d->price) {
        n += snprintf(buf + n, sizeof buf - n, "Ticket: $%d  ", d->price);
    }

    if (d->upkeep) {
        n += snprintf(buf + n, sizeof buf - n, "Upkeep: $%d/day", d->upkeep);
    }

    if (d->unlockPop > G.eco.population) {
        snprintf(buf + n, sizeof buf - n, "\nLocked: needs %d citizens", d->unlockPop);
    }

    snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s", buf);
    G.ui.tooltipTimer = 0.1f;
}

#define TOOLBAR_H  166
#define CARD_W     92
#define CARD_H     96
#define CARD_GAP   6
#define MINIMAP_SZ 196

static bool Card(Rectangle r, Texture2D tex, const char* name, const char* sub, bool active,
                 bool locked) {
    Claim(r);
    bool hov = Hover(r);
    DrawNinePatchTex(TexGet(active ? "ui/uipack/Yellow/Default/button_square_depth_flat.png"
                                   : (hov ? "ui/uipack/Blue/Default/button_square_depth_flat.png"
                                          : "ui/uipack/Grey/Default/button_square_depth_flat.png")),
                     r, 10, WHITE);
    float fs = 13;
    float textTop = r.y + r.height - 38; /* two text lines above the 4px button lip */
    if (tex.id) {
        float box = textTop - r.y - 6;
        float s = fminf((r.width - 12) / tex.width, box / tex.height);
        DrawTextureEx(tex,
                      (Vector2){r.x + r.width / 2 - tex.width * s / 2,
                                r.y + 4 + box / 2 - tex.height * s / 2},
                      0, s, locked ? Fade(BLACK, 0.5f) : WHITE);
    }

    if (locked) {
        Texture2D lk = Icon("locked");
        float s = 26.0f / (lk.height ? lk.height : 26);
        DrawTextureEx(lk, (Vector2){r.x + r.width / 2 - lk.width * s / 2, r.y + 14}, 0, s, WHITE);
    }

    Color tc = active ? (Color){70, 50, 10, 255} : (hov ? WHITE : (Color){50, 52, 64, 255});
    char nm[48];
    FitText(nm, sizeof nm, name, fs, r.width - 8);
    DrawTextEx(UiFontNarrow(), nm, (Vector2){r.x + r.width / 2 - TextW(nm, fs) / 2, textTop}, fs, 1,
               tc);
    if (sub) {
        DrawTextEx(UiFontNarrow(), sub,
                   (Vector2){r.x + r.width / 2 - TextW(sub, fs) / 2, textTop + 16}, fs, 1,
                   active ? tc
                          : (locked ? (Color){170, 60, 50, 255}
                                    : (hov ? COL_GOLD : (Color){30, 110, 40, 255})));
    }

    return Clicked(r);
}

/* Small arrow button used to page through card rows. */
static bool PageArrow(Rectangle r, bool left, const char* tip) {
    return IconButtonColor(r,
                           TexGet(left ? "ui/uipack/Blue/Default/arrow_decorative_w_small.png"
                                       : "ui/uipack/Blue/Default/arrow_decorative_e_small.png"),
                           false, tip);
}

static void Toolbar(void) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    Rectangle panel = {6, H - TOOLBAR_H - 6, (float)W - 12 - MINIMAP_SZ - 6, TOOLBAR_H};
    Panel(panel);

    /* category tabs */
    struct {
        BuildCategory c;
        const char* icon;
        bool preview;
    } tabs[] = {
        {CAT_ROADS, "roads/road-crossroad", true},
        {CAT_HOUSING, "home", false},
        {CAT_SHOPS, "shoppingCart", false},
        {CAT_INDUSTRY, "wrench", false},
        {CAT_FUN, "joystick", false},
        {CAT_PARKS, "suburban/tree-large", true},
        {CAT_SERVICES, "warning", false},
        {CAT_SEASONAL, "holiday/snowman-hat", true},
        {CAT_CATALOG, "menuGrid", false},
    };

    float tx = panel.x + 16, ty = panel.y + 12, tabW = 42, tabH = 40;

    for (int i = 0; i < CAT_COUNT; i++) {
        Texture2D ic = tabs[i].preview ? PreviewGet(tabs[i].icon) : Icon(tabs[i].icon);
        Rectangle r = {tx + i * (tabW + 4), ty, tabW, tabH};

        if (IconButtonEx(r, ic, G.ui.tab == tabs[i].c, CategoryName(tabs[i].c), !tabs[i].preview)) {
            G.ui.tab = tabs[i].c;
            PlaySfx(SFX_SWITCH);
        }
    }

    float hx = tx + CAT_COUNT * (tabW + 4) + 10;
    TextBold(CategoryName(G.ui.tab), hx, ty + 10, 20, COL_GOLD);
    hx += TextBoldW(CategoryName(G.ui.tab), 20) + 20;
    float headerRight = panel.x + panel.width - 16;

    if (G.ui.tool != TOOL_SELECT && hx + 120 <= headerRight) {
        Rectangle cr = {headerRight - 120, ty, 120, tabH};

        if (Button(cr, "Cancel", Icon("cross"), false, "Back to select tool (Esc / right-click)")) {
            SelectTool(TOOL_SELECT, -1);
        }
        /* key prompts: [R] rotate  [Esc] cancel, right-aligned before the button */
        float px = cr.x - 12;

        struct {
            const char* tex;
            const char* label;
            bool show;
        } hints[2] = {
            {"ui/prompts/keyboard_escape.png", "cancel", true},
            {"ui/prompts/keyboard_r.png", "rotate", G.ui.tool == TOOL_BUILD},
        };

        for (int i = 0; i < 2; i++) {
            if (!hints[i].show) {
                continue;
            }

            Texture2D k = TexGet(hints[i].tex);
            float ks = 30.0f / (k.height ? k.height : 30);
            float w = k.width * ks + 6 + TextW(hints[i].label, 15);

            if (px - w < hx) {
                break;
            }

            px -= w;
            DrawTextureEx(k, (Vector2){px, ty + tabH / 2 - 17}, 0, ks, WHITE);
            Text(hints[i].label, px + k.width * ks + 6, ty + tabH / 2 - 9, 15, COL_DIM);
            px -= 18;
        }

        headerRight = px;
    }

    /* cards */
    float cy = panel.y + 12 + tabH + 10, cw = CARD_W, ch = CARD_H;
    float cx = panel.x + 16, maxX = panel.x + panel.width - 16;

    if (G.ui.tab == CAT_ROADS) {
        struct {
            const char *name, *prev, *sub;
            ToolType t;
            int brush;
            const char* tip;
        } it[] = {
            {"Road", "roads/road-straight", "$25/tile", TOOL_ROAD, 0,
             "Roads: cars drive here, people walk on the sidewalks. Drag to build."},
            {"Park Path", "coaster/path-straight", "$10/tile", TOOL_PATH, 0,
             "Pedestrian path with fences. Cheap, no cars. Drag to build."},
            {"Bulldoze", "graveyard/debris", "refund 40%", TOOL_BULLDOZE, 0,
             "Remove buildings, roads and paths. Drag for an area. (B)"},
            {"Grass", "coaster/grass", "$15/tile", TOOL_TERRAIN, TERRAIN_GRASS,
             "Paint grass terrain"},
            {"Sand", "pirate/patch-sand", "$15/tile", TOOL_TERRAIN, TERRAIN_SAND,
             "Paint sandy beach terrain"},
            {"Water", "pirate/boat-row-small", "$15/tile", TOOL_TERRAIN, TERRAIN_WATER,
             "Dig ponds, canals and lakes"},
        };

        for (int i = 0; i < 6; i++) {
            Rectangle r = {cx + i * (cw + CARD_GAP), cy, cw, ch};

            if (r.x + r.width > maxX) {
                break;
            }

            bool act = G.ui.tool == it[i].t &&
                       (it[i].t != TOOL_TERRAIN || G.ui.terrainBrush == it[i].brush);
            if (Hover(r)) {
                SetTooltip(it[i].tip);
            }

            if (Card(r, PreviewGet(it[i].prev), it[i].name, it[i].sub, act, false)) {
                SelectTool(it[i].t, -1);
                G.ui.terrainBrush = it[i].brush;
            }
        }

        return;
    }

    float arrowW = 30;

    if (G.ui.tab == CAT_CATALOG) {
        int packs = CatalogPackCount();

        if (packs <= 0) {
            Text("No asset packs found.", cx, cy + 30, 16, COL_DIM);
            return;
        }

        G.ui.catalogPack = ((G.ui.catalogPack % packs) + packs) % packs;
        int count = CatalogModelCount(G.ui.catalogPack);
        int perPage = (int)((maxX - cx - 2 * (arrowW + CARD_GAP) + CARD_GAP) / (cw + CARD_GAP));

        if (perPage < 1) {
            perPage = 1;
        }

        int pages = count > 0 ? (count + perPage - 1) / perPage : 1;

        if (G.ui.catalogPage >= pages) {
            G.ui.catalogPage = pages - 1;
        }

        /* pack selector lives in the header row */
        float px = hx;

        if (px + 36 * 2 + 160 <= headerRight) {
            if (IconButtonColor((Rectangle){px, ty + 2, 32, 36},
                                TexGet("ui/uipack/Grey/Default/arrow_basic_w.png"), false,
                                "Previous pack")) {
                G.ui.catalogPack = (G.ui.catalogPack + packs - 1) % packs;
                G.ui.catalogPage = 0;
            }

            char title[64];
            float titleW = fminf(220, headerRight - px - 2 * 40 - 10);
            FitText(title, sizeof title, CatalogPackTitle(G.ui.catalogPack), 16, titleW);
            Text(title, px + 40, ty + 2, 16, COL_TEXT);
            Text(TextFormat("%d models - page %d/%d", count, G.ui.catalogPage + 1, pages), px + 40,
                 ty + 22, 13, COL_DIM);
            float nx = px + 40 +
                       fmaxf(TextW(title, 16), TextW(TextFormat("%d models - page %d/%d", count,
                                                                G.ui.catalogPage + 1, pages),
                                                     13)) +
                       8;
            if (IconButtonColor((Rectangle){nx, ty + 2, 32, 36},
                                TexGet("ui/uipack/Grey/Default/arrow_basic_e.png"), false,
                                "Next pack")) {
                G.ui.catalogPack = (G.ui.catalogPack + 1) % packs;
                G.ui.catalogPage = 0;
            }
        }

        if (PageArrow((Rectangle){cx, cy + ch / 2 - 22, arrowW, 40}, true, "Previous page")) {
            G.ui.catalogPage = G.ui.catalogPage > 0 ? G.ui.catalogPage - 1 : pages - 1;
        }

        float gx = cx + arrowW + CARD_GAP;

        for (int i = 0; i < perPage; i++) {
            int mi = G.ui.catalogPage * perPage + i;

            if (mi >= count) {
                break;
            }

            const char* path = CatalogModelPath(G.ui.catalogPack, mi);
            Rectangle r = {gx + i * (cw + CARD_GAP), cy, cw, ch};
            const char* nm = strchr(path, '/') ? strchr(path, '/') + 1 : path;
            const char* prefixes[] = {
                "building-", "character-", "animal-", "coaster-", "low-detail-building-",
                "block-",    "road-",      "detail-", NULL};
            for (int p = 0; prefixes[p]; p++) {
                if (strncmp(nm, prefixes[p], strlen(prefixes[p])) == 0 &&
                    strlen(nm) > strlen(prefixes[p])) {
                    nm += strlen(prefixes[p]);
                    break;
                }
            }

            bool act = G.ui.tool == TOOL_BUILD && G.ui.buildDef >= 0 &&
                       strcmp(DEFS[G.ui.buildDef].id, path) == 0;
            if (Hover(r)) {
                SetTooltip(TextFormat("%s\nDecoration ($10). Any model from any pack!", path));
            }

            if (Card(r, PreviewGet(path), nm, "$10", act, false)) {
                int d = DefCatalog(path);

                if (d >= 0) {
                    SelectTool(TOOL_BUILD, d);
                }
            }
        }

        if (PageArrow((Rectangle){gx + perPage * (cw + CARD_GAP), cy + ch / 2 - 22, arrowW, 40},
                      false, "Next page")) {
            G.ui.catalogPage = (G.ui.catalogPage + 1) % pages;
        }

        return;
    }

    /* regular categories */
    static float scroll[CAT_COUNT];
    int items[256], n = 0;

    for (int i = 0; i < DEF_COUNT && n < 256; i++) {
        if (DEFS[i].cat == G.ui.tab) {
            items[n++] = i;
        }
    }

    int fit = (int)((maxX - cx + CARD_GAP) / (cw + CARD_GAP));
    bool paged = n > fit;

    if (paged) {
        /* leave room for the arrows on both ends */
        fit = (int)((maxX - cx - 2 * (arrowW + CARD_GAP) + CARD_GAP) / (cw + CARD_GAP));

        if (fit < 1) {
            fit = 1;
        }

        if (Hover(panel)) {
            scroll[G.ui.tab] -= GetMouseWheelMove() * 2;
        }

        if (PageArrow((Rectangle){cx, cy + ch / 2 - 22, arrowW, 40}, true, "Scroll left")) {
            scroll[G.ui.tab] -= fit;
        }

        if (PageArrow((Rectangle){maxX - arrowW, cy + ch / 2 - 22, arrowW, 40}, false,
                      "Scroll right")) {
            scroll[G.ui.tab] += fit;
        }

        cx += arrowW + CARD_GAP;
    }

    scroll[G.ui.tab] = Clamp(scroll[G.ui.tab], 0, (float)(n > fit ? n - fit : 0));
    int start = (int)scroll[G.ui.tab];

    for (int k = start, idx = 0; k < n && idx < fit; k++, idx++) {
        int di = items[k];
        const BuildingDef* d = &DEFS[di];
        Rectangle r = {cx + idx * (cw + CARD_GAP), cy, cw, ch};
        bool locked = d->unlockPop > G.eco.population;
        bool act = G.ui.tool == TOOL_BUILD && G.ui.buildDef == di;

        if (Hover(r)) {
            DefTooltip(di);
        }

        if (Card(r, PreviewGet(d->preview ? d->preview : (d->variantCount ? d->variants[0] : "")),
                 d->name, locked ? TextFormat("%d pop", d->unlockPop) : FmtMoney((float)d->cost),
                 act, locked)) {
            if (locked) {
                PlaySfx(SFX_ERROR);
                Notify(TextFormat("%s unlocks at %d citizens.", d->name, d->unlockPop),
                       EMO_QUESTION, ORANGE, -1, -1);
            } else {
                SelectTool(TOOL_BUILD, di);
            }
        }
    }

    if (paged) {
        const char* info =
            TextFormat("%d-%d of %d", start + 1, start + fit < n ? start + fit : n, n);
        if (TextW(info, 14) + hx < headerRight) {
            Text(info, headerRight - TextW(info, 14), ty + 12, 14, COL_DIM);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Minimap                                                              */
/* ------------------------------------------------------------------ */
static Color MiniColor(int x, int z) {
    Tile* t = &G.tiles[x][z];

    if (t->way == WAY_ROAD) {
        return (Color){90, 95, 110, 255};
    }

    if (t->way == WAY_PATH) {
        return (Color){230, 220, 190, 255};
    }

    if (t->building >= 0) {
        const BuildingDef* d = &DEFS[G.buildings[t->building].def];

        switch (d->kind) {
            case KIND_HOME:
                return (Color){120, 200, 120, 255};
            case KIND_SHOP:
                return (Color){90, 160, 240, 255};
            case KIND_WORK:
            case KIND_ENERGY:
                return (Color){240, 200, 80, 255};
            case KIND_VENUE:
                return (Color){240, 110, 200, 255};
            case KIND_SERVICE:
            case KIND_CEMETERY:
                return (Color){200, 90, 90, 255};
            default:
                return (Color){40, 120, 50, 255};
        }
    }

    if (t->terrain == TERRAIN_WATER) {
        return (Color){60, 140, 210, 255};
    }

    if (t->terrain == TERRAIN_SAND) {
        return (Color){230, 210, 150, 255};
    }

    return G.season == SEASON_WINTER ? (Color){220, 230, 240, 255} : (Color){100, 170, 80, 255};
}

static void Minimap(void) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    float size = MINIMAP_SZ;
    Rectangle r = {W - size - 6, H - size - 6, size, size};
    Vector2 c = {r.x + size / 2, r.y + size / 2};
    float mapR = size / 2 * 0.86f; /* radius of the map disc inside the ring */
    s_minimapTimer -= GetFrameTime();

    if (s_minimapTimer <= 0) {
        BeginTextureMode(s_minimap);
        ClearBackground(BLANK);

        /* only the tiles inside the round frame; the ring hides the stepped edge */
        float half = MAP_W / 2.0f;

        for (int x = 0; x < MAP_W; x++) {
            for (int z = 0; z < MAP_H; z++) {
                float dx = x + 0.5f - half, dz = z + 0.5f - half;

                if (dx * dx + dz * dz <= (half + 0.5f) * (half + 0.5f)) {
                    DrawRectangle(x * 3, z * 3, 3, 3, MiniColor(x, z));
                }
            }
        }

        for (int i = 0; i < MAX_CITIZENS; i++) {
            Citizen* z = &G.citizens[i];

            if (!z->alive || z->state == CS_HOME || z->state == CS_INSIDE) {
                continue;
            }

            DrawRectangle((int)(z->pos.x * 3) - 1, (int)(z->pos.z * 3) - 1, 2, 2,
                          z->npc == 1 ? RED : WHITE);
        }

        EndTextureMode();
        s_minimapTimer = 0.5f;
    }

    Claim(r);
    DrawCircleV((Vector2){c.x + 3, c.y + 5}, size / 2 - 2, Fade(BLACK, 0.3f));
    DrawCircleV(c, mapR + 2, (Color){60, 140, 210, 255}); /* sea behind the disc */
    Rectangle inner = {c.x - mapR, c.y - mapR, 2 * mapR, 2 * mapR};
    DrawTexturePro(
        s_minimap.texture,
        (Rectangle){0, 0, (float)s_minimap.texture.width, -(float)s_minimap.texture.height}, inner,
        (Vector2){0}, 0, WHITE);

    /* camera: view circle plus a heading arrow */
    float sx = inner.width / MAP_W, sz = inner.height / MAP_H;
    Vector2 cp = {inner.x + G.rig.target.x * sx, inner.y + G.rig.target.z * sz};
    DrawCircleLinesV(cp, G.rig.dist * sx * 0.8f, Fade(WHITE, 0.9f));
    Texture2D arrow = TexGet("ui/adventure/minimap_arrow_a.png");

    if (arrow.id) {
        float as = 18;
        DrawTexturePro(arrow, (Rectangle){0, 0, (float)arrow.width, (float)arrow.height},
                       (Rectangle){cp.x, cp.y, as, as}, (Vector2){as / 2, as / 2}, -G.rig.yaw,
                       WHITE);
    } else {
        float yr = G.rig.yaw * DEG2RAD;
        DrawLineEx(cp, (Vector2){cp.x - sinf(yr) * 12, cp.y - cosf(yr) * 12}, 2, YELLOW);
    }

    /* wooden ring frame with N/E/S/W letters on it */
    Texture2D ring = TexGet("ui/adventure/minimap_ring_brown.png");

    if (ring.id) {
        DrawTexturePro(ring, (Rectangle){0, 0, (float)ring.width, (float)ring.height}, r,
                       (Vector2){0}, 0, WHITE);
    } else {
        DrawRing(c, mapR, size / 2, 0, 360, 48, (Color){150, 100, 50, 255});
    }

    const char* dirs[4] = {"n", "e", "s", "w"};
    Vector2 off[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    float ringR = size / 2 * 0.90f, ls = 20;

    for (int i = 0; i < 4; i++) {
        Texture2D t = TexGet(TextFormat("ui/adventure/minimap_compass_toon_%s.png", dirs[i]));

        if (t.id) {
            DrawTexturePro(t, (Rectangle){0, 0, (float)t.width, (float)t.height},
                           (Rectangle){c.x + off[i].x * ringR - ls / 2,
                                       c.y + off[i].y * ringR - ls / 2, ls, ls},
                           (Vector2){0}, 0, WHITE);
        }
    }

    Vector2 m = Mouse();

    if (Hover(r) && CheckCollisionPointCircle(m, c, mapR) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        G.rig.target.x = (m.x - inner.x) / sx;
        G.rig.target.z = (m.y - inner.y) / sz;
        s_clickConsumed = true;
    }
}

static void FocusTownHall(void) {
    for (int i = 0; i < G.buildingCount; i++) {
        if (G.buildings[i].alive && strcmp(DEFS[G.buildings[i].def].id, "townhall") == 0) {
            CameraFocus(BuildingCenter(&G.buildings[i]));
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/* On-screen camera pad (mobile controls pack)                          */
/* ------------------------------------------------------------------ */
static void CameraPad(void) {
    int H = GetScreenHeight();
    float btn = 34, gap = 4, padSize = 3 * btn + 2 * gap;
    float x = 16, y = H - TOOLBAR_H - 6 - 12 - padSize;

    /* subtle round backdrop that groups the arrow cross */
    DrawCircleV((Vector2){x + padSize / 2, y + padSize / 2}, padSize / 2 + 8,
                Fade((Color){20, 24, 38, 255}, 0.35f));

    /* arrow cross: hold a button to pan the camera */
    struct {
        const char* icon;
        int col, row;
        float dx, dy;
    } arrows[4] = {
        {"arrowUp", 1, 0, 0, -1},
        {"arrowLeft", 0, 1, -1, 0},
        {"arrowRight", 2, 1, 1, 0},
        {"arrowDown", 1, 2, 0, 1},
    };

    float dx = 0, dy = 0;

    for (int i = 0; i < 4; i++) {
        Rectangle r = {x + arrows[i].col * (btn + gap), y + arrows[i].row * (btn + gap), btn, btn};
        IconButton(r, Icon(arrows[i].icon), false, "Hold to pan (WASD / arrows)");

        if (Hover(r) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            dx += arrows[i].dx;
            dy += arrows[i].dy;
            s_clickConsumed = true;
        }
    }

    if (dx != 0 || dy != 0) {
        float yr = G.rig.yaw * DEG2RAD;
        Vector3 fwd = {-sinf(yr), 0, -cosf(yr)}, right = {cosf(yr), 0, -sinf(yr)};
        float sp = G.rig.dist * GetFrameTime() * 1.2f;
        G.rig.target = Vector3Add(G.rig.target, Vector3Scale(right, dx * sp));
        G.rig.target = Vector3Add(G.rig.target, Vector3Scale(fwd, -dy * sp));
    }

    /* 2x2 grid of camera buttons, vertically centred on the pad */
    float bx = x + padSize + 12, by = y + padSize / 2 - btn - gap / 2;

    if (IconButton((Rectangle){bx, by, btn, btn}, TexGet("ui/mobile/icon_arrow_rotate.png"), false,
                   "Rotate (Q/E)")) {
        G.rig.targetYaw += 45;
    }

    if (IconButton((Rectangle){bx + btn + gap, by, btn, btn},
                   TexGet("ui/mobile/icon_size_larger.png"), false, "Zoom in (wheel / +)")) {
        G.rig.targetDist = Clamp(G.rig.targetDist * 0.8f, 4, 60);
    }

    if (IconButton((Rectangle){bx, by + btn + gap, btn, btn},
                   TexGet("ui/mobile/icon_crosshair.png"), false, "Jump to town hall (H)")) {
        FocusTownHall();
    }

    if (IconButton((Rectangle){bx + btn + gap, by + btn + gap, btn, btn},
                   TexGet("ui/mobile/icon_size_smaller.png"), false, "Zoom out (wheel / -)")) {
        G.rig.targetDist = Clamp(G.rig.targetDist * 1.25f, 4, 60);
    }
}

/* ------------------------------------------------------------------ */
/* Notifications                                                        */
/* ------------------------------------------------------------------ */
static void Notes(void) {
    float y = 80;

    for (int i = 0; i < MAX_NOTES; i++) {
        Note* n = &G.notes[i];

        if (n->timer <= 0) {
            continue;
        }

        n->timer -= GetFrameTime();
        float a = Clamp01(n->timer);
        char line[sizeof n->text];
        float maxW = fminf(560, GetScreenWidth() * 0.42f);

        if (G.town.type != REQ_NONE) {
            /* stay clear of the request card in the top centre */
            maxW = fminf(maxW,
                         GetScreenWidth() / 2.0f - fminf(430, GetScreenWidth() * 0.34f) / 2 - 24);
        }

        FitText(line, sizeof line, n->text, 15, maxW - 66);
        float w = TextW(line, 15) + 66;
        Rectangle r = {10 - (1 - Clamp01((8 - n->timer) * 4)) * 60, y, w, 40};
        Claim(r);
        DrawRectangleRounded((Rectangle){r.x + 2, r.y + 4, r.width, r.height}, 0.2f, 6,
                             Fade(BLACK, 0.25f * a));
        DrawNinePatchTex(TexGet("ui/rpg/panel_beigeLight.png"), r, 12, Fade(WHITE, a));
        DrawRectangleRounded((Rectangle){r.x + 6, r.y + 7, 5, r.height - 14}, 1.0f, 4,
                             Fade(n->color, a));
        Texture2D e = EmoteTex((Emote)n->icon);
        float es = 28.0f / (e.height ? e.height : 28);
        DrawTextureEx(e, (Vector2){r.x + 16, r.y + 6}, 0, es, Fade(WHITE, a));
        DrawTextEx(UiFontNarrow(), line, (Vector2){r.x + 52, r.y + 12}, 15, 1,
                   Fade((Color){80, 55, 35, 255}, a));
        if (Hover(r) && strcmp(line, n->text) != 0) {
            SetTooltip(n->text);
        }

        if (Clicked(r)) {
            if (n->focusBuilding >= 0 && G.buildings[n->focusBuilding].alive) {
                CameraFocus(BuildingCenter(&G.buildings[n->focusBuilding]));
                G.ui.selectedBuilding = n->focusBuilding;
                G.ui.selectedCitizen = -1;
            } else if (n->focusCitizen >= 0 && G.citizens[n->focusCitizen].alive) {
                G.ui.selectedCitizen = n->focusCitizen;
                G.ui.selectedBuilding = -1;
            }

            n->timer = fminf(n->timer, 0.3f);
        }

        y += 46;
    }
}

/* ------------------------------------------------------------------ */
/* Inspectors                                                           */
/* ------------------------------------------------------------------ */
#define INK      (Color){80, 55, 35, 255}
#define INK_SOFT (Color){120, 90, 60, 255}
#define INK_LINK (Color){40, 90, 140, 255}
#define INK_HOT  (Color){30, 120, 200, 255}
#define INK_BAD  (Color){170, 45, 35, 255}
#define INK_OK   (Color){40, 120, 50, 255}

static float s_inspectorBottom; /* last frame's inspector bottom edge, 0 when hidden */

/* Inspector panel on the right. Its height comes from the previous frame's content. */
static Rectangle InspectorFrame(float* lastHeight) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    float top = TOPBAR_H + 14;

    /* may grow over the minimap column on small screens; the minimap then hides */
    float maxH = H - 12 - top;
    float h = Clamp(*lastHeight > 0 ? *lastHeight : 300, 120, maxH);
    Rectangle r = {W - 362.0f, top, 356, h};
    Parchment(r);
    s_inspectorBottom = r.y + r.height;

    /* on small screens long content is clipped to the panel (ended in UiDraw) */
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height - 6);
    return r;
}

/* Single line of inspector text, shortened to fit `maxW`. */
static void InkText(const char* t, float x, float y, float size, Color c, float maxW) {
    char buf[160];
    FitText(buf, sizeof buf, t, size, maxW);
    DrawTextEx(UiFontNarrow(), buf, (Vector2){x, y}, size, 1, c);
}

static void InkLabelValue(const char* label, const char* value, float x, float y, float w,
                          Color valueColor) {
    float lw = TextW(label, 15);
    DrawTextEx(UiFontNarrow(), label, (Vector2){x, y}, 15, 1, INK_SOFT);
    InkText(value, x + lw + 8, y, 15, valueColor, w - lw - 8);
}

/* The current town request, top centre under the bar. */
static float s_requestBottom; /* bottom edge of the card this frame (0 = none) */

static void RequestCard(void) {
    Town* t = &G.town;
    s_requestBottom = 0;
    t->flash = fmaxf(0, t->flash - GetFrameTime());

    if (t->type == REQ_NONE && t->flash <= 0) {
        return;
    }

    float w = fminf(430, GetScreenWidth() * 0.34f), x = GetScreenWidth() / 2.0f - w / 2;
    float y = TOPBAR_H + 12;

    if (t->type == REQ_NONE) {
        /* short banner after a request ends */
        const char* msg = t->lastWon ? "Request complete!" : "Request missed...";
        Rectangle r = {x + w / 2 - 130, y, 260, 40};
        float a = Clamp01(t->flash);
        DrawRectangleRounded(r, 0.5f, 8, Fade((Color){20, 24, 38, 230}, a));
        DrawRectangleRoundedLinesEx(r, 0.5f, 8, 2, Fade(t->lastWon ? COL_GOLD : COL_BAD, a));
        float tw = TextBoldW(msg, 22);
        TextBold(msg, r.x + r.width / 2 - tw / 2, r.y + 8, 22,
                 Fade(t->lastWon ? COL_GOLD : COL_BAD, a));
        s_requestBottom = r.y + r.height;
        return;
    }

    Rectangle r = {x, y, w, 112};
    Parchment(r);

    /* header: who asks and what for */
    Texture2D e = EmoteTex(EMO_IDEA);
    DrawTextureEx(e, (Vector2){r.x + 12, r.y + 10}, 0, 30.0f / (e.height ? e.height : 30), WHITE);
    char head[64];
    FitText(head, sizeof head, RequestTitle(), 20, w - 170);
    DrawTextEx(UiFont(), head, (Vector2){r.x + 50, r.y + 12}, 20, 1, INK);
    const char* rw = TextFormat("+%s", FmtMoney(t->reward * (1.0f + 0.25f * fminf(t->streak, 4))));
    float rwW = TextW(rw, 18);
    DrawTextEx(UiFont(), rw, (Vector2){r.x + w - rwW - 22, r.y + 13}, 18, 1, INK_OK);

    char quote[128];
    snprintf(quote, sizeof quote, "\"%s\"", t->text);
    InkText(quote, r.x + 16, r.y + 44, 15, INK, w - 32);
    InkText(TextFormat("- %s%s", t->asker,
                       t->streak > 0 ? TextFormat("    Streak x%d", t->streak + 1) : ""),
            r.x + 16, r.y + 62, 14, INK_SOFT, w - 32);

    /* progress and deadline */
    int prog = RequestProgress();
    float span = (float)(t->goal - t->start);
    float v = t->type == REQ_HAPPY ? G.eco.avgHappiness / (float)t->goal
                                   : (span > 0 ? (prog - t->start) / span : 0);
    const char* ptxt =
        t->type == REQ_HAPPY
            ? TextFormat("%d%% / %d%%", (int)G.eco.avgHappiness, t->goal)
            : TextFormat("%d / %d", prog - t->start < 0 ? 0 : prog - t->start, t->goal - t->start);
    float ptW = TextW(ptxt, 15);
    Bar((Rectangle){r.x + 16, r.y + 86, w - 130 - ptW, 14}, v, "Green");
    DrawTextEx(UiFontNarrow(), ptxt, (Vector2){r.x + w - 106 - ptW, r.y + 84}, 15, 1, INK);

    int hrs = (int)ceilf(t->minutesLeft / 60);
    bool urgent = t->minutesLeft < t->duration * 0.25f;
    const char* left = TextFormat("%dh left", hrs);
    float lw = TextW(left, 15);
    Color lc = urgent && fmodf(GetTime(), 1.0f) < 0.6f ? INK_BAD : INK_SOFT;
    DrawTextEx(UiFontNarrow(), left, (Vector2){r.x + w - lw - 22, r.y + 84}, 15, 1, lc);

    if (Hover(r)) {
        SetTooltip(TextFormat("\"%s\" Meet it before the deadline.%s", t->text,
                              t->askerIdx >= 0 ? " Click to see who asked." : ""));
    }

    if (Clicked(r) && t->askerIdx >= 0 && G.citizens[t->askerIdx].alive) {
        G.ui.selectedCitizen = t->askerIdx;
        G.ui.selectedBuilding = -1;
        CameraFocus(G.citizens[t->askerIdx].pos);
    }

    s_requestBottom = r.y + r.height;
}

static void CitizenInspector(void) {
    static float lastH;
    int ci = G.ui.selectedCitizen;

    if (ci < 0 || ci >= MAX_CITIZENS || !G.citizens[ci].alive) {
        G.ui.selectedCitizen = -1;
        s_followCitizen = false;
        return;
    }

    Citizen* c = &G.citizens[ci];
    Rectangle r = InspectorFrame(&lastH);
    float x = r.x + 20, y = r.y + 18, w = r.width - 40;

    /* header: flag, name, follow & close buttons */
    Texture2D flag = FlagTex(c->flag);
    float fs = 22.0f / (flag.height ? flag.height : 22);
    DrawTextureEx(flag, (Vector2){x, y + 2}, 0, fs, WHITE);
    float nameX = x + flag.width * fs + 10;
    char name[48];
    FitText(name, sizeof name, c->name, 20, r.x + r.width - 96 - nameX);
    DrawTextEx(UiFont(), name, (Vector2){nameX, y + 2}, 20, 1, INK);

    if (ParchIconButton((Rectangle){r.x + r.width - 48, r.y + 12, 34, 36}, Icon("cross"), false,
                        "Close")) {
        G.ui.selectedCitizen = -1;
        s_followCitizen = false;
        return;
    }

    if (ParchIconButton((Rectangle){r.x + r.width - 88, r.y + 12, 34, 36}, Icon("target"),
                        s_followCitizen, "Follow with camera")) {
        s_followCitizen = !s_followCitizen;
    }

    y += 36;

    const char* kind =
        c->npc == 1
            ? "Raider"
            : (c->npc == 2
                   ? "Tourist"
                   : (c->age < 16
                          ? "Child"
                          : (c->age >= 67 ? "Retired" : (c->job >= 0 ? "Worker" : "Unemployed"))));
    InkText(TextFormat("Age %d  -  %s  -  %s", (int)c->age, kind, c->flag), x, y, 15, INK_SOFT, w);
    y += 22;
    const char* traits = TextFormat("%s, %s", TraitName(c->traits[0]), TraitName(c->traits[1]));
    InkText(traits, x, y, 15, INK_LINK, w);

    if (Hover((Rectangle){x, y, fminf(w, TextW(traits, 15)), 18})) {
        SetTooltip(TextFormat("%s: %s\n%s: %s", TraitName(c->traits[0]), TraitDesc(c->traits[0]),
                              TraitName(c->traits[1]), TraitDesc(c->traits[1])));
    }

    y += 28;

    /* mood + needs, all bars share one column */
    float barX = x + 104, barW = w - 104;
    Texture2D mood = EmoteTex(MoodEmote(c->happiness));
    float ms = 24.0f / (mood.height ? mood.height : 24);
    DrawTextureEx(mood, (Vector2){x, y - 3}, 0, ms, WHITE);
    DrawTextEx(UiFontNarrow(), TextFormat("%d%%", (int)c->happiness), (Vector2){x + 30, y + 1}, 17,
               1, INK);
    Bar((Rectangle){barX, y + 1, barW, 18}, c->happiness / 100, NeedBarColor(c->happiness));
    y += 30;

    for (int n = 0; n < NEED_COUNT; n++) {
        DrawTextEx(UiFontNarrow(), NeedName((NeedType)n), (Vector2){x, y}, 15, 1, INK);
        Bar((Rectangle){barX, y + 1, barW, 15}, c->needs[n] / 100, NeedBarColor(c->needs[n]));
        y += 21;
    }

    y += 8;
    DrawLineEx((Vector2){x, y}, (Vector2){x + w, y}, 1, Fade(INK_SOFT, 0.4f));
    y += 10;

    /* facts */
    InkLabelValue("Wallet", FmtMoney(c->money), x, y, w, INK);
    y += 20;
    InkLabelValue(
        "Doing",
        TextFormat("%s%s", ActivityName(c->act), c->state == CS_WALKING ? " (walking)" : ""), x, y,
        w, INK);
    y += 20;

    if (c->target >= 0 && c->target < G.buildingCount && G.buildings[c->target].alive &&
        c->state != CS_IDLE) {
        InkLabelValue(c->state == CS_WALKING ? "Going to" : "At", G.buildings[c->target].name, x, y,
                      w, INK);
        y += 20;
    }

    bool hasHome = c->home >= 0 && c->home < G.buildingCount && G.buildings[c->home].alive;
    bool hasJob = c->job >= 0 && c->job < G.buildingCount && G.buildings[c->job].alive;
    InkLabelValue("Home", hasHome ? G.buildings[c->home].name : "none", x, y, w, INK);
    y += 20;
    InkLabelValue("Job", hasJob ? G.buildings[c->job].name : "none", x, y, w, INK);
    y += 20;

    if (c->partner >= 0 && c->partner < MAX_CITIZENS && G.citizens[c->partner].alive) {
        Texture2D heart = EmoteTex(EMO_HEART);
        float hs = 18.0f / (heart.height ? heart.height : 18);
        const char* lbl = "Partner";
        float lw = TextW(lbl, 15);
        DrawTextEx(UiFontNarrow(), lbl, (Vector2){x, y}, 15, 1, INK_SOFT);
        DrawTextureEx(heart, (Vector2){x + lw + 6, y - 1}, 0, hs, WHITE);
        float px = x + lw + 6 + heart.width * hs + 4;
        Rectangle pr = {px, y, fminf(w - (px - x), TextW(G.citizens[c->partner].name, 15)), 18};
        InkText(G.citizens[c->partner].name, px, y, 15,
                Hover(pr) ? INK_HOT : (Color){170, 50, 90, 255}, w - (px - x));
        if (Clicked(pr)) {
            G.ui.selectedCitizen = c->partner;
        }

        y += 20;
    }

    if (c->friendCount > 0) {
        const char* lbl = "Friends";
        float lw = TextW(lbl, 15) + 8;
        DrawTextEx(UiFontNarrow(), lbl, (Vector2){x, y}, 15, 1, INK_SOFT);
        float fx = x + lw;

        for (int f = 0; f < c->friendCount && f < MAX_FRIENDS; f++) {
            int oi = c->friends[f];

            if (oi < 0 || oi >= MAX_CITIZENS || !G.citizens[oi].alive) {
                continue;
            }
            /* first name only */
            char nm[24];
            int k = 0;

            while (G.citizens[oi].name[k] && G.citizens[oi].name[k] != ' ' && k < 23) {
                nm[k] = G.citizens[oi].name[k];
                k++;
            }

            nm[k] = 0;
            float nw = TextW(nm, 15);

            if (fx + nw > x + w) { /* wrap onto the next line, aligned after the label */
                fx = x + lw;
                y += 20;
            }

            Rectangle fr = {fx, y, nw, 18};
            DrawTextEx(UiFontNarrow(), nm, (Vector2){fx, y}, 15, 1, Hover(fr) ? INK_HOT : INK_LINK);

            if (Clicked(fr)) {
                G.ui.selectedCitizen = oi;
            }

            fx += nw + 12;
        }

        y += 20;
    }

    if (c->pet >= 0) {
        DrawTextEx(UiFontNarrow(), "Has a pet companion", (Vector2){x, y}, 15, 1, INK_OK);
        y += 20;
    }

    if (c->sickness > 0) {
        DrawTextEx(UiFontNarrow(), "Feeling sick", (Vector2){x, y}, 15, 1, INK_BAD);
        y += 20;
    }

    /* thought bubble */
    if (c->thoughtTimer > 0 && c->thought[0]) {
        y += 8;
        const char* q = TextFormat("\"%s\"", c->thought);
        float textW = w - 56;
        float th = TextWrapHeight(q, textW, 15);
        Rectangle tb = {r.x + 12, y, r.width - 24, fmaxf(44, th + 18)};
        DrawNinePatchTex(TexGet("ui/rpg/panelInset_beige.png"), tb, 14, WHITE);
        Texture2D em = EmoteTex(c->emote != EMO_NONE ? c->emote : EMO_IDEA);
        float es = 28.0f / (em.height ? em.height : 28);
        DrawTextureEx(em, (Vector2){tb.x + 8, tb.y + tb.height / 2 - 14}, 0, es, WHITE);
        TextWrapEx(q, (Rectangle){tb.x + 46, tb.y + tb.height / 2 - (th - 4) / 2, textW, th}, 15,
                   (Color){60, 45, 30, 255}, true);
        y += tb.height;
    }

    lastH = y + 16 - r.y;

    if (s_followCitizen && c->state != CS_HOME && c->state != CS_INSIDE) {
        G.rig.target = Vector3Lerp(G.rig.target, c->pos, Clamp01(GetFrameTime() * 4));
    }
}

static void BuildingInspector(void) {
    static float lastH;
    int bi = G.ui.selectedBuilding;

    if (bi < 0 || bi >= G.buildingCount || !G.buildings[bi].alive) {
        G.ui.selectedBuilding = -1;
        return;
    }

    Building* b = &G.buildings[bi];
    const BuildingDef* d = &DEFS[b->def];
    bool home = d->kind == KIND_HOME;
    Rectangle r = InspectorFrame(&lastH);
    float x = r.x + 20, y = r.y + 18, w = r.width - 40;

    /* header: preview, names, close button */
    int variant =
        d->variantCount ? ((b->variant % d->variantCount) + d->variantCount) % d->variantCount : 0;
    Texture2D pv =
        PreviewGet(d->preview ? d->preview : (d->variantCount ? d->variants[variant] : ""));
    if (d->variantCount && !d->partCount) {
        pv = PreviewGet(d->variants[variant]);
    }

    float pvSize = 64;

    if (pv.id) {
        float ps = pvSize / fmaxf(pv.width, pv.height);
        DrawTextureEx(pv, (Vector2){x, y}, 0, ps, WHITE);
    }

    float hx = x + pvSize + 12, hw = r.x + r.width - 56 - hx;
    bool sameName = strcmp(b->name, d->name) == 0;
    char nm[64];
    FitText(nm, sizeof nm, b->name, 18, hw);
    DrawTextEx(UiFont(), nm, (Vector2){hx, y + (sameName ? 20 : 8)}, 18, 1, INK);

    if (!sameName) {
        InkText(d->name, hx, y + 34, 15, INK_SOFT, hw);
    }

    if (ParchIconButton((Rectangle){r.x + r.width - 48, r.y + 12, 34, 36}, Icon("cross"), false,
                        "Close")) {
        G.ui.selectedBuilding = -1;
        return;
    }

    y += pvSize + 14;

    bool needsRoad = d->kind != KIND_DECOR && d->kind != KIND_ENERGY;
    const char* status =
        b->onFire > 0
            ? "ON FIRE!"
            : (b->built < 1 ? TextFormat("Under construction %d%%", (int)(b->built * 100))
                            : ((b->entX < 0 && needsRoad) ? "No road access!" : "Operating"));
    Color sc = b->onFire > 0 || (b->entX < 0 && needsRoad) ? INK_BAD : INK_OK;
    DrawTextEx(UiFontNarrow(), status, (Vector2){x, y}, 17, 1, sc);
    y += 26;

    if (d->desc && d->desc[0]) {
        y += TextWrap(d->desc, (Rectangle){x, y, w, 200}, 14, (Color){110, 85, 60, 255}) + 6;
    }

    DrawLineEx((Vector2){x, y}, (Vector2){x + w, y}, 1, Fade(INK_SOFT, 0.4f));
    y += 10;

    int staff = 0, res = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        if (!G.citizens[i].alive) {
            continue;
        }

        if (G.citizens[i].job == bi) {
            staff++;
        }

        if (G.citizens[i].home == bi && G.citizens[i].npc == 0) {
            res++;
        }
    }

    float barX = x + 150, barW = w - 150;

    if (home) {
        InkLabelValue("Residents", TextFormat("%d / %d", res, d->capacity), x, y, w, INK);
        y += 22;
    }

    if (d->jobs) {
        InkLabelValue("Staff", TextFormat("%d / %d", staff, d->jobs), x, y, barX - x, INK);
        Bar((Rectangle){barX, y + 1, barW, 16}, staff / (float)d->jobs, "Blue");
        y += 22;
    }

    if (d->kind == KIND_SHOP || d->kind == KIND_VENUE) {
        InkLabelValue("Visitors now", TextFormat("%d / %d", b->visitors, d->capacity), x, y, w,
                      INK);
        y += 22;
        InkLabelValue("Ticket", FmtMoney(d->price * G.eco.priceLevel), x, y, w, INK);
        y += 22;
        InkLabelValue("Visits today", TextFormat("%d", b->visitsToday), x, y, w, INK);
        y += 22;
        DrawTextEx(UiFontNarrow(), "Rating", (Vector2){x, y}, 15, 1, INK_SOFT);
        Bar((Rectangle){barX, y + 1, barW, 16}, b->rating / 100, NeedBarColor(b->rating));
        y += 22;
    }

    if (d->kind == KIND_WORK || d->kind == KIND_ENERGY || d->kind == KIND_SHOP ||
        d->kind == KIND_VENUE) {
        InkLabelValue("Revenue today", FmtMoney(b->revenueToday), x, y, w, INK);
        y += 22;
        InkLabelValue("Revenue total", FmtMoney(b->revenueTotal), x, y, w, INK);
        y += 22;
    }

    if (d->kind == KIND_CEMETERY) {
        InkLabelValue("Resting here", TextFormat("%d / %d", b->residents, d->capacity), x, y, w,
                      INK);
        y += 22;
    }

    if (d->upkeep) {
        InkLabelValue("Upkeep", TextFormat("%s/day", FmtMoney((float)d->upkeep)), x, y, w, INK);
        y += 22;
    }

    /* residents in two columns */
    if (home && res > 0) {
        y += 4;
        float colW = w / 2;
        int col = 0;

        for (int i = 0; i < MAX_CITIZENS; i++) {
            Citizen* c = &G.citizens[i];

            if (!c->alive || c->home != bi || c->npc) {
                continue;
            }

            float cx = x + col * colW;
            Rectangle cr = {cx, y, colW - 6, 20};
            Texture2D mood = EmoteTex(MoodEmote(c->happiness));
            float ms = 18.0f / (mood.height ? mood.height : 18);
            DrawTextureEx(mood, (Vector2){cx, y - 1}, 0, ms, WHITE);
            InkText(c->name, cx + 22, y, 15, Hover(cr) ? INK_HOT : INK, colW - 30);

            if (Clicked(cr)) {
                G.ui.selectedCitizen = i;
                G.ui.selectedBuilding = -1;
                return;
            }

            if (++col == 2) {
                col = 0;
                y += 22;
            }
        }

        if (col) {
            y += 22;
        }
    }

    /* actions */
    y += 10;
    float bw = (w - 10) / 2;

    if (strcmp(d->id, "townhall") != 0 &&
        ParchButton((Rectangle){x, y, bw, 42}, "Demolish", Icon("trashcan"), false,
                    "Remove this building (40% refund)")) {
        RemoveBuilding(bi, true);
        PlaySfx(SFX_DEMOLISH);
        G.ui.selectedBuilding = -1;
        return;
    }

    if (ParchButton((Rectangle){x + bw + 10, y, bw, 42}, "Focus", Icon("zoom"), true,
                    "Move camera here")) {
        CameraFocus(BuildingCenter(b));
    }

    y += 42;
    lastH = y + 18 - r.y;
}

/* ------------------------------------------------------------------ */
/* Windows                                                              */
/* ------------------------------------------------------------------ */
/* Red "X" button from UI Pack Adventure (falls back to the icon button). */
static bool WindowCloseButton(Rectangle r) {
    Texture2D t = TexGet("ui/adventure/button_red_close.png");

    if (!t.id) {
        return IconButton(r, Icon("cross"), false, "Close (Esc)");
    }

    Claim(r);
    bool hov = Hover(r);
    Rectangle d = r;

    if (hov && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        d.y += 2;
    }

    DrawTexturePro(t, (Rectangle){0, 0, (float)t.width, (float)t.height}, d, (Vector2){0}, 0,
                   hov ? (Color){255, 225, 215, 255} : WHITE);

    if (hov) {
        SetTooltip("Close (Esc)");
    }

    if (Clicked(r)) {
        PlaySfx(SFX_CLICK);
        return true;
    }

    return false;
}

/* Centred modal window with a ribbon title. Content should start at r.y + WIN_TOP. */
#define WIN_TOP 44

static Rectangle WindowFrame(const char* title, float w, float h) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    w = fminf(w, W - 40.0f);
    h = fminf(h, H - TOPBAR_H - 60.0f);
    Rectangle r = {roundf(W / 2.0f - w / 2),
                   roundf(TOPBAR_H + 6 + (H - TOPBAR_H - 6) / 2.0f - h / 2), w, h};
    /* solid backing so the HUD underneath doesn't bleed through */
    DrawRectangleRounded((Rectangle){r.x + 3, r.y + 3, r.width - 6, r.height - 6}, 0.06f, 6,
                         (Color){24, 30, 50, 255});
    Panel(r);

    /* hanging banner title (UI Pack Adventure); only the middle stretches */
    Texture2D banner = TexGet("ui/adventure/banner_hanging.png");
    float fs = 20, bh = 64;
    float tw = TextBoldW(title, fs);
    float bw = fmaxf(tw + 110, 220);
    Rectangle br = {roundf(r.x + r.width / 2 - bw / 2), r.y - bh / 2 - 4, bw, bh};

    if (banner.id) {
        Draw3SliceH(banner, 96, br, WHITE);
    } else {
        DrawRectangleRounded(br, 0.4f, 8, (Color){178, 64, 54, 255});
    }

    /* the ribbon's text band sits a little above its vertical centre */
    TextBold(title, br.x + br.width / 2 - tw / 2, br.y + bh * 0.47f - fs / 2, fs, WHITE);

    if (WindowCloseButton((Rectangle){r.x + r.width - 70, r.y + 16, 54, 28})) {
        s_window = W_NONE;
        PlaySfx(SFX_CLOSE);
    }

    return r;
}

static void Graph(Rectangle r, const float* data, int n, Color c, const char* label, bool money) {
    DrawRectangleRec(r, Fade(BLACK, 0.3f));
    DrawRectangleLinesEx(r, 1, Fade(WHITE, 0.2f));
    Text(label, r.x + 6, r.y + 4, 15, COL_DIM);

    if (n < 2) {
        Text("(data after day 1)", r.x + 6, r.y + 24, 14, COL_DIM);
        return;
    }

    float mn = data[0], mx = data[0];

    for (int i = 0; i < n; i++) {
        mn = fminf(mn, data[i]);
        mx = fmaxf(mx, data[i]);
    }

    if (mx - mn < 1) {
        mx += 1;
        mn -= 1;
    }

    for (int i = 0; i < n - 1; i++) {
        Vector2 a = {r.x + 8 + (r.width - 16) * i / (n - 1),
                     r.y + r.height - 8 - (r.height - 30) * (data[i] - mn) / (mx - mn)};
        Vector2 b = {r.x + 8 + (r.width - 16) * (i + 1) / (n - 1),
                     r.y + r.height - 8 - (r.height - 30) * (data[i + 1] - mn) / (mx - mn)};
        DrawLineEx(a, b, 3, c);
    }

    const char* last = money ? FmtMoney(data[n - 1]) : TextFormat("%d", (int)data[n - 1]);
    Text(last, r.x + r.width - TextW(last, 15) - 6, r.y + 4, 15, c);
}

static void Slider(Rectangle r, float* v, float mn, float mx, const char* label,
                   const char* valueText) {
    Claim(r);
    Text(label, r.x, r.y - 22, 16, COL_TEXT);
    Text(valueText, r.x + r.width - TextW(valueText, 16), r.y - 22, 16, COL_GOLD);
    Texture2D track = TexGet("ui/uipack/Grey/Default/slide_horizontal_grey.png");
    Texture2D handle = TexGet("ui/uipack/Yellow/Default/slide_hangle.png");
    DrawNinePatchTex(track, (Rectangle){r.x, r.y + r.height / 2 - 4, r.width, 8}, 3, WHITE);
    float t = (*v - mn) / (mx - mn);
    float hx = r.x + t * r.width;

    if (handle.id) {
        DrawTexture(handle, (int)(hx - handle.width / 2),
                    (int)(r.y + r.height / 2 - handle.height / 2), WHITE);
    } else {
        DrawCircle((int)hx, (int)(r.y + r.height / 2), 9, GOLD);
    }

    if (Hover((Rectangle){r.x - 10, r.y - 4, r.width + 20, r.height + 8}) &&
        IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        float nt = Clamp01((Mouse().x - r.x) / r.width);
        *v = mn + nt * (mx - mn);
        s_clickConsumed = true;
    }
}

static void StatsWindow(void) {
    Rectangle r = WindowFrame("Town Hall Report", 800, 540);
    float x = r.x + 28, y = r.y + WIN_TOP + 18, w = r.width - 56;
    Economy* e = &G.eco;
    float gw = (w - 2 * 14) / 3;
    Graph((Rectangle){x, y, gw, 120}, e->history, e->historyCount, COL_GOLD, "Treasury", true);
    Graph((Rectangle){x + gw + 14, y, gw, 120}, e->popHistory, e->historyCount, SKYBLUE,
          "Population", false);
    Graph((Rectangle){x + 2 * (gw + 14), y, gw, 120}, e->happyHistory, e->historyCount, LIME,
          "Happiness", false);
    y += 138;

    int jobs = 0, filled = 0, unemployed = 0;

    for (int i = 0; i < G.buildingCount; i++) {
        if (G.buildings[i].alive) {
            jobs += DEFS[G.buildings[i].def].jobs;
        }
    }

    for (int i = 0; i < MAX_CITIZENS; i++) {
        Citizen* c = &G.citizens[i];

        if (!c->alive || c->npc) {
            continue;
        }

        if (c->job >= 0) {
            filled++;
        } else if (c->age >= 16 && c->age < 67) {
            unemployed++;
        }
    }

    /* key figures in a 3-column grid of label / value pairs */
    const char* labels[9] = {
        "Income yesterday", "Expenses yesterday", "Jobs filled", "Unemployed", "Housing",
        "Arrivals",         "Departures",         "Births",      "Deaths"};
    Color colors[9] = {COL_GOOD,
                       COL_BAD,
                       COL_TEXT,
                       unemployed ? COL_GOLD : COL_TEXT,
                       COL_TEXT,
                       COL_TEXT,
                       e->departures ? COL_BAD : COL_TEXT,
                       COL_TEXT,
                       COL_TEXT};
    char values[9][32];
    snprintf(values[0], 32, "+%s", FmtMoney(e->incomeYesterday));
    snprintf(values[1], 32, "-%s", FmtMoney(e->expensesYesterday));
    snprintf(values[2], 32, "%d / %d", filled, jobs);
    snprintf(values[3], 32, "%d", unemployed);
    snprintf(values[4], 32, "%d / %d", e->population, e->housingTotal);
    snprintf(values[5], 32, "%d", e->arrivals);
    snprintf(values[6], 32, "%d", e->departures);
    snprintf(values[7], 32, "%d", e->births);
    snprintf(values[8], 32, "%d", e->deaths);
    float colW = (w - 2 * 24) / 3;

    for (int i = 0; i < 9; i++) {
        float fx = x + (i % 3) * (colW + 24), fy = y + (i / 3) * 24;
        Text(labels[i], fx, fy, 15, COL_DIM);
        Text(values[i], fx + colW - TextW(values[i], 16), fy, 16, colors[i]);
    }

    y += 3 * 24 + 36;

    float tax = e->taxRate * 100;
    float sw = (w - 48) / 2;
    Slider((Rectangle){x, y, sw, 20}, &tax, 0, 30, "Tax rate", TextFormat("%d%%", (int)tax));
    e->taxRate = roundf(tax) / 100.0f;
    float price = e->priceLevel;
    Slider((Rectangle){x + sw + 48, y, sw, 20}, &price, 0.5f, 2.0f, "Ticket prices",
           TextFormat("x%.2f", price));
    e->priceLevel = roundf(price * 20) / 20.0f;
    y += 32;
    Text("Higher taxes and prices = more money, but grumpier citizens.", x, y, 14, COL_DIM);
    y += 34;

    /* medals & rank */
    DrawLineEx((Vector2){x, y}, (Vector2){x + w, y}, 1, Fade(COL_BORDER, 0.3f));
    y += 14;
    TextBold("Medals", x, y, 18, COL_GOLD);
    Texture2D rk = RankTex(TownRank());
    float rkS = 26.0f / (rk.height ? rk.height : 26);
    const char* rank = TextFormat("Rank: %s", RankName(TownRank()));
    float rankW = TextW(rank, 16);
    Text(rank, x + w - rankW, y + 2, 16, COL_GOLD);
    DrawTextureEx(rk, (Vector2){x + w - rankW - 8 - rk.width * rkS, y - 4}, 0, rkS, WHITE);
    y += 32;
    float slot = w / 9;

    for (int i = 0; i < 9; i++) {
        bool got = e->medals & (1 << i);
        Texture2D m =
            TexGet(TextFormat("ui/medals/%s_medal%d.png", got ? "shaded" : "flat", i + 1));
        float maxH = r.y + r.height - 20 - y;
        float ms = m.height ? fminf(1.0f, maxH / m.height) : 1;
        Rectangle mr = {x + i * slot, y, slot, m.height * ms};
        DrawTextureEx(m, (Vector2){mr.x + slot / 2 - m.width * ms / 2, mr.y}, 0, ms,
                      got ? WHITE : Fade(BLACK, 0.45f));
        if (Hover(mr)) {
            SetTooltip(TextFormat("%s%s\n%s", MedalName(i), got ? " (earned!)" : "", MedalDesc(i)));
        }
    }
}

static void PoliciesWindow(void) {
    float rowH = 78;
    Rectangle r = WindowFrame("Town Policies", 780, WIN_TOP + 74 + POLICY_COUNT * rowH + 50);
    float x = r.x + 28, y = r.y + WIN_TOP + 14, w = r.width - 56;
    float total = PoliciesDailyCost();
    Text("Programmes paid from the treasury every morning. Costs grow with your population.", x, y,
         15, COL_DIM);
    y += 24;
    const char* sum = TextFormat("Active policies cost %s / day", FmtMoney(total));
    Text(sum, x, y, 16, total > 0 ? COL_GOLD : COL_DIM);
    const char* inc = TextFormat("Yesterday: +%s  -%s", FmtMoney(G.eco.incomeYesterday),
                                 FmtMoney(G.eco.expensesYesterday));
    Text(inc, x + w - TextW(inc, 15), y + 1, 15, COL_DIM);
    y += 34;

    float btnW = 120, costW = 130;
    float textW = w - btnW - costW - 24;

    for (int p = 0; p < POLICY_COUNT; p++) {
        PolicyId id = (PolicyId)p;
        bool on = PolicyOn(id);
        Rectangle row = {x - 8, y - 6, w + 16, rowH - 8};
        DrawRectangleRounded(row, 0.12f, 6, Fade(on ? COL_GOLD : WHITE, on ? 0.10f : 0.04f));

        TextBold(PolicyName(id), x, y, 18, on ? COL_GOLD : COL_TEXT);
        TextWrap(PolicyDesc(id), (Rectangle){x, y + 24, textW, rowH - 30}, 14, COL_DIM);

        const char* cost = TextFormat("%s / day", FmtMoney(PolicyCost(id)));
        float midY = y + (rowH - 8) / 2 - 6;
        Text(cost, x + w - btnW - 16 - TextW(cost, 16), midY - 2, 16, on ? COL_BAD : COL_DIM);

        Rectangle br = {x + w - btnW, midY - 18, btnW, 40};

        if (Button(br, on ? "Repeal" : "Enact", (Texture2D){0}, on,
                   on ? "Stop this policy (no refund for today)"
                      : "Start this policy. It is paid every morning.")) {
            if (!on && G.eco.money < PolicyCost(id)) {
                PlaySfx(SFX_ERROR);
                Notify(TextFormat("Not enough money to run %s.", PolicyName(id)), EMO_ALERT, RED,
                       -1, -1);
            } else {
                G.policies ^= 1u << p;
                LogEvent("Policy %s: %s", on ? "repealed" : "enacted", PolicyName(id));
                PlaySfx(on ? SFX_SWITCH : SFX_CASH);

                if (id == POLICY_CLEAN_AIR) {
                    WorldUpdateFields(); /* pollution changes right away */
                }
            }
        }

        y += rowH;
    }

    y += 4;
    Text("If the treasury runs dry, every policy is suspended.", x, y, 14, COL_DIM);
}

static void CitizensWindow(void) {
    Rectangle r = WindowFrame("Citizens", 720, 560);

    /* leave a gutter on the right for the scrollbar */
    float x = r.x + 28, w = r.width - 56 - 24;
    Text("Unhappiest first. Click a row to inspect.", x, r.y + 22, 14, COL_DIM);

    /* column layout: flag+mood | name | age | activity | mood % | wallet */
    float colName = x + 56, colAge = x + w * 0.40f, colAct = x + w * 0.48f;
    float colMood = x + w * 0.78f, colMoney = x + w;
    float y = r.y + WIN_TOP + 20;
    Text("Name", colName, y, 13, COL_DIM);
    Text("Age", colAge, y, 13, COL_DIM);
    Text("Doing", colAct, y, 13, COL_DIM);
    Text("Mood", colMood, y, 13, COL_DIM);
    Text("Wallet", colMoney - TextW("Wallet", 13), y, 13, COL_DIM);
    y += 20;
    DrawLineEx((Vector2){x, y}, (Vector2){x + w, y}, 1, Fade(COL_BORDER, 0.3f));
    y += 6;

    float rowH = 28;
    Rectangle list = {x, y, w, r.y + r.height - 20 - y};

    if (Hover(list)) {
        s_citizenScroll -= GetMouseWheelMove() * 3;
    }

    int idx[MAX_CITIZENS], n = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        if (G.citizens[i].alive && G.citizens[i].npc == 0) {
            idx[n++] = i;
        }
    }
    /* insertion sort by happiness ascending so problems show first */
    for (int i = 1; i < n; i++) {
        int v = idx[i], k = i - 1;

        while (k >= 0 && G.citizens[idx[k]].happiness > G.citizens[v].happiness) {
            idx[k + 1] = idx[k];
            k--;
        }

        idx[k + 1] = v;
    }

    int rows = (int)(list.height / rowH);

    if (rows < 1) {
        rows = 1;
    }

    float maxScroll = (float)(n > rows ? n - rows : 0);

    /* scrollbar: drag or click the track to jump */
    if (n > rows) {
        Rectangle track = {x + w + 14, list.y, 16, rows * rowH};
        Texture2D tt = TexGet("ui/adventure/scrollbar_grey.png");
        Texture2D th = TexGet("ui/adventure/scrollbar_brown.png");
        Draw3SliceV(tt, tt.width / 2.0f, track, Fade(WHITE, 0.45f));
        float thumbH = fmaxf(32, track.height * rows / (float)n);
        float thumbY =
            track.y + (track.height - thumbH) * (maxScroll > 0 ? s_citizenScroll / maxScroll : 0);
        Draw3SliceV(th, th.width / 2.0f, (Rectangle){track.x, thumbY, track.width, thumbH}, WHITE);
        Rectangle hit = {track.x - 6, track.y, track.width + 12, track.height};
        Claim(hit);

        if (Hover(hit) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float t = (Mouse().y - track.y - thumbH / 2) / (track.height - thumbH);
            s_citizenScroll = Clamp01(t) * maxScroll;
            s_clickConsumed = true;
        }
    }

    s_citizenScroll = Clamp(s_citizenScroll, 0, maxScroll);
    int start = (int)s_citizenScroll;

    for (int k = start; k < n && k < start + rows; k++) {
        Citizen* c = &G.citizens[idx[k]];
        Rectangle rr = {x - 6, y, w + 12, rowH - 2};

        if ((k - start) % 2) {
            DrawRectangleRec(rr, Fade(WHITE, 0.03f));
        }

        if (Hover(rr)) {
            DrawRectangleRec(rr, Fade(WHITE, 0.10f));
        }

        float ty = y + rowH / 2 - 9;
        Texture2D fl = FlagTex(c->flag);
        float fs = 18.0f / (fl.height ? fl.height : 18);
        DrawTextureEx(fl, (Vector2){x, y + rowH / 2 - 10}, 0, fs, WHITE);
        Texture2D mood = EmoteTex(MoodEmote(c->happiness));
        float ms = 22.0f / (mood.height ? mood.height : 22);
        DrawTextureEx(mood, (Vector2){x + 28, y + rowH / 2 - 12}, 0, ms, WHITE);
        char buf[48];
        Text(FitText(buf, sizeof buf, c->name, 16, colAge - colName - 10), colName, ty, 16,
             COL_TEXT);
        Text(TextFormat("%d", (int)c->age), colAge, ty, 16, COL_DIM);
        Text(FitText(buf, sizeof buf, ActivityName(c->act), 16, colMood - colAct - 10), colAct, ty,
             16, COL_DIM);
        Text(TextFormat("%d%%", (int)c->happiness), colMood, ty, 16,
             c->happiness > 50 ? COL_GOOD : COL_BAD);
        const char* money = FmtMoney(c->money);
        Text(money, colMoney - TextW(money, 16), ty, 16, COL_GOLD);

        if (Clicked(rr)) {
            G.ui.selectedCitizen = idx[k];
            G.ui.selectedBuilding = -1;

            if (c->state != CS_HOME && c->state != CS_INSIDE) {
                CameraFocus(c->pos);
            } else if (c->target >= 0 && c->target < G.buildingCount) {
                CameraFocus(BuildingCenter(&G.buildings[c->target]));
            }

            s_window = W_NONE;
        }

        y += rowH;
    }

    if (n == 0) {
        Text("Nobody lives here yet. Build some houses!", x, y + 10, 18, COL_DIM);
    } else if (n > rows) {
        const char* info =
            TextFormat("%d-%d of %d  (scroll)", start + 1, start + rows < n ? start + rows : n, n);
        Text(info, r.x + r.width - 84 - TextW(info, 13), r.y + 22, 13, COL_DIM);
    }
}

static void LogWindow(void) {
    Rectangle r = WindowFrame("Town Chronicle", 700, 520);
    float x = r.x + 28, y = r.y + WIN_TOP + 16, w = r.width - 56;
    int rows = (int)((r.y + r.height - 20 - y) / 24);

    for (int i = G.logCount - 1, k = 0; i >= 0 && k < rows; i--, k++) {
        char buf[sizeof G.log[0]];
        Text(FitText(buf, sizeof buf, G.log[i], 16, w), x, y, 16, k == 0 ? COL_TEXT : COL_DIM);
        y += 24;
    }

    if (G.logCount == 0) {
        Text("Nothing has happened yet.", x, y, 16, COL_DIM);
    }
}

static void KeyRow(float x, float y, float w, const char* key, const char* what) {
    Texture2D t = TexGet(TextFormat("ui/prompts/%s.png", key));
    float iconW = 30;

    if (t.id) {
        float s = iconW / fmaxf(t.width, t.height);
        DrawTextureEx(t, (Vector2){x, y + 13 - t.height * s / 2}, 0, s, WHITE);
    } else {
        Text(key, x, y + 4, 16, COL_GOLD);
    }

    char buf[64];
    Text(FitText(buf, sizeof buf, what, 16, w - iconW - 12), x + iconW + 12, y + 5, 16, COL_TEXT);
}

static void HelpWindow(void) {
    static const char* intro =
        "Build homes and roads, then give your citizens food, fun, shops and nature. Every "
        "citizen has needs, two personality traits, friends and feelings. Happy towns attract "
        "newcomers and tourists; miserable citizens move away. Newcomers only come if there is "
        "work, so add jobs as you add homes. Residents also ask you for things: meet a request "
        "before its deadline for cash and a mood boost, and chain them for a streak bonus.";
    static const char* tips =
        "Tips: buildings need a road or path touching their entrance (yellow arrow). Factories "
        "pollute - keep them away from homes. Trash bins stop litter near food stalls. Fire "
        "stations, clinics and police make people feel safe. The Catalog tab lets you place ANY "
        "model from every asset pack as decoration.";
    static const char* keys[][2] = {
        {"keyboard_w", "WASD / arrows: pan camera"},
        {"keyboard_q", "Q / E: rotate camera"},
        {"mouse_scroll", "Wheel: zoom"},
        {"mouse_right", "Right-drag: pan / cancel tool"},
        {"mouse_left", "Click: select, build, drag roads"},
        {"keyboard_r", "R: rotate building"},
        {"keyboard_space", "Space: pause"},
        {"keyboard_1", "1 2 3: game speed"},
        {"keyboard_b", "B: bulldoze tool"},
        {"keyboard_o", "O: data overlays"},
        {"keyboard_tab", "Tab: stats & medals"},
        {"keyboard_c", "C: citizens list"},
        {"keyboard_p", "P: town policies"},
        {"keyboard_l", "L: event log"},
        {"keyboard_f5", "F5 / F9: quick save / load"},
        {"keyboard_f2", "F2: toggle shadows"},
        {"keyboard_h", "H: jump to town hall"},
        {"keyboard_escape", "Esc: menu / cancel"},
    };
    int keyCount = (int)(sizeof keys / sizeof keys[0]);
    float winW = fminf(820, GetScreenWidth() - 40.0f), w = winW - 64;
    float rowH = 34;
    float introH = TextWrapHeight(intro, w, 16), tipsH = TextWrapHeight(tips, w, 15);
    float h = WIN_TOP + 16 + introH + 14 + (keyCount / 2) * rowH + 16 + tipsH + 24;

    Rectangle r = WindowFrame("How to play", winW, h);
    float x = r.x + 32, y = r.y + WIN_TOP + 16;
    y += TextWrap(intro, (Rectangle){x, y, w, introH}, 16, COL_DIM) + 14;
    float colW = (w - 24) / 2;

    for (int i = 0; i < keyCount; i++) {
        KeyRow(x + (i % 2) * (colW + 24), y + (i / 2) * rowH, colW, keys[i][0], keys[i][1]);
    }

    y += (keyCount / 2) * rowH + 16;
    DrawLineEx((Vector2){x, y - 8}, (Vector2){x + w, y - 8}, 1, Fade(COL_BORDER, 0.3f));
    TextWrap(tips, (Rectangle){x, y, w, r.y + r.height - y}, 15, COL_DIM);
}

/* Menu row with a checkbox (UI Pack Adventure) on the right showing its state. */
static bool ToggleButton(Rectangle r, const char* label, Texture2D icon, bool on, const char* tip) {
    bool clicked = Button((Rectangle){r.x, r.y, r.width - 48, r.height}, label, icon, false, tip);
    Rectangle box = {r.x + r.width - 40, r.y + r.height / 2 - 18, 36, 36};
    Texture2D t = TexGet(on ? "ui/adventure/checkbox_beige_checked.png"
                            : "ui/adventure/checkbox_beige_empty.png");
    Claim(box);

    if (t.id) {
        DrawTexturePro(t, (Rectangle){0, 0, (float)t.width, (float)t.height}, box, (Vector2){0}, 0,
                       Hover(box) ? (Color){255, 240, 220, 255} : WHITE);
    }

    if (Clicked(box)) {
        PlaySfx(SFX_CLICK);
        clicked = true;
    }

    return clicked;
}

static void MenuWindow(void) {
    Rectangle r = WindowFrame("Menu", 400, WIN_TOP + 16 + 8 * 52 + 14);
    float x = r.x + 44, y = r.y + WIN_TOP + 16, w = r.width - 88, bh = 44, step = 52;

    if (Button((Rectangle){x, y, w, bh}, "Resume", Icon("right"), false, NULL)) {
        s_window = W_NONE;
    }

    y += step;

    if (Button((Rectangle){x, y, w, bh}, "Save game", Icon("save"), false, "Quick save (F5)")) {
        if (SaveGame("tinytopia.sav")) {
            Notify("Game saved.", EMO_STAR, LIME, -1, -1);
        } else {
            Notify("Could not save the game!", EMO_EXCLAIM, RED, -1, -1);
        }

        s_window = W_NONE;
    }

    y += step;

    if (Button((Rectangle){x, y, w, bh}, "Load game", Icon("import"), false, "Quick load (F9)")) {
        if (LoadGame("tinytopia.sav")) {
            Notify("Game loaded.", EMO_STAR, LIME, -1, -1);
        } else {
            Notify("No save found.", EMO_QUESTION, ORANGE, -1, -1);
        }

        s_window = W_NONE;
    }

    y += step;

    if (ToggleButton((Rectangle){x, y, w, bh}, "Shadows", Icon("contrast"), G.settings.shadows,
                     "Toggle shadows (F2)")) {
        G.settings.shadows = !G.settings.shadows;
    }

    y += step;

    if (ToggleButton((Rectangle){x, y, w, bh}, "Effects", Icon("star"), G.settings.postfx,
                     "Bloom, filmic tonemapping, anti-aliasing (F3)")) {
        G.settings.postfx = !G.settings.postfx;
    }

    y += step;

    if (ToggleButton((Rectangle){x, y, w, bh}, "Sound",
                     Icon(G.settings.sfxVol > 0 ? "audioOn" : "audioOff"), G.settings.sfxVol > 0,
                     NULL)) {
        G.settings.sfxVol = G.settings.sfxVol > 0 ? 0 : 0.7f;
    }

    y += step;

    if (Button((Rectangle){x, y, w, bh}, "Title screen", Icon("home"), false, NULL)) {
        s_window = W_NONE;
        G.screen = SCREEN_TITLE;
    }

    y += step;

    if (Button((Rectangle){x, y, w, bh}, "Quit", Icon("power"), false, NULL)) {
        G.requestQuit = true;
    }
}

/* ------------------------------------------------------------------ */
/* Tooltip & cursor                                                     */
/* ------------------------------------------------------------------ */
static void Tooltip(void) {
    if (G.ui.tooltipTimer <= 0 || !G.ui.tooltip[0]) {
        return;
    }

    G.ui.tooltipTimer -= GetFrameTime();
    Vector2 m = Mouse();
    float w = 0, h = 10;
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s", G.ui.tooltip);

    for (char* line = strtok(tmp, "\n"); line; line = strtok(NULL, "\n")) {
        w = fmaxf(w, TextW(line, 16));
        h += 20;
    }

    w = fminf(w + 24, 760);
    Rectangle r = {m.x + 22, m.y + 12, w, h + 4};

    if (r.x + r.width > GetScreenWidth()) {
        r.x = GetScreenWidth() - r.width - 4;
    }

    if (r.y + r.height > GetScreenHeight()) {
        r.y = m.y - r.height - 6;
    }

    DrawRectangleRounded(r, 0.15f, 6, (Color){20, 24, 38, 240});
    DrawRectangleRoundedLinesEx(r, 0.15f, 6, 1.5f, COL_BORDER);
    snprintf(tmp, sizeof tmp, "%s", G.ui.tooltip);
    float y = r.y + 7;
    bool first = true;

    for (char* line = strtok(tmp, "\n"); line; line = strtok(NULL, "\n")) {
        Text(line, r.x + 12, y, 16, first ? COL_GOLD : COL_TEXT);
        y += 20;
        first = false;
    }
}

static void Cursor(void) {
    const char* name = "pointer_c";

    if (G.ui.mouseOverUI) {
        name = "hand_point";
    } else if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
        name = "hand_closed";
    } else {
        switch (G.ui.tool) {
            case TOOL_BUILD:
                name = "tool_hammer";
                break;
            case TOOL_ROAD:
            case TOOL_PATH:
                name = "drawing_pencil";
                break;
            case TOOL_BULLDOZE:
                name = "tool_axe";
                break;
            case TOOL_TERRAIN:
                name = "tool_shovel";
                break;
            default:
                break;
        }
    }

    Texture2D t = TexGet(TextFormat("ui/cursors/%s.png", name));

    if (t.id) {
        HideCursor();
        DrawTextureEx(t, Mouse(), 0, 1.0f, WHITE);
    } else {
        ShowCursor();
    }
}

/* ------------------------------------------------------------------ */
/* Public                                                               */
/* ------------------------------------------------------------------ */
void UiUpdate(void) {
    if (IsKeyPressed(KEY_F1)) {
        s_window = s_window == W_HELP ? W_NONE : W_HELP;
    }

    if (IsKeyPressed(KEY_TAB)) {
        s_window = s_window == W_STATS ? W_NONE : W_STATS;
    }

    if (IsKeyPressed(KEY_C)) {
        s_window = s_window == W_CITIZENS ? W_NONE : W_CITIZENS;
    }

    if (IsKeyPressed(KEY_L)) {
        s_window = s_window == W_LOG ? W_NONE : W_LOG;
    }

    if (IsKeyPressed(KEY_P)) {
        s_window = s_window == W_POLICIES ? W_NONE : W_POLICIES;
    }

    if (IsKeyPressed(KEY_O)) {
        if (!G.ui.overlay) {
            G.ui.overlay = true;
            G.ui.overlayType = 0;
        } else if (++G.ui.overlayType > 4) {
            G.ui.overlay = false;
        }
    }

    if (IsKeyPressed(KEY_B)) {
        SelectTool(TOOL_BULLDOZE, -1);
        G.ui.tab = CAT_ROADS;
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        /* Esc closes an open window, otherwise clears the selection or opens the menu.
         * An active build tool is cancelled by BuildUpdate. */
        if (s_window != W_NONE) {
            s_window = W_NONE;
            PlaySfx(SFX_CLOSE);
        } else if (G.ui.tool != TOOL_SELECT) {
            /* handled by BuildUpdate */
        } else if (G.ui.selectedBuilding >= 0 || G.ui.selectedCitizen >= 0) {
            G.ui.selectedBuilding = G.ui.selectedCitizen = -1;
            s_followCitizen = false;
        } else {
            s_window = W_MENU;
            PlaySfx(SFX_OPEN);
        }
    }

    if (IsKeyPressed(KEY_H)) {
        FocusTownHall();
    }
}

void UiDraw(void) {
    s_overNext = false;
    s_clickConsumed = false;
    bool modal = s_window != W_NONE;

    /* HUD: inert while a modal window is open */
    s_inputBlocked = modal;
    TopBar();
    Notes();
    RequestCard();
    Toolbar();
    float minimapTop = GetScreenHeight() - MINIMAP_SZ - 6.0f;

    if (s_inspectorBottom <= minimapTop - 4) {
        Minimap();
    }

    CameraPad();
    s_inspectorBottom = 0;

    if (G.ui.selectedCitizen >= 0) {
        CitizenInspector();
        EndScissorMode();
    } else if (G.ui.selectedBuilding >= 0) {
        BuildingInspector();
        EndScissorMode();
    }

    s_inputBlocked = false;

    if (modal) {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, 0.45f));

        switch (s_window) {
            case W_STATS:
                StatsWindow();
                break;
            case W_CITIZENS:
                CitizensWindow();
                break;
            case W_LOG:
                LogWindow();
                break;
            case W_HELP:
                HelpWindow();
                break;
            case W_MENU:
                MenuWindow();
                break;
            case W_POLICIES:
                PoliciesWindow();
                break;
        }
        /* the whole screen belongs to the window: no world clicks behind it */
        s_overNext = true;
    }

    if (G.ui.tool == TOOL_BUILD && G.ui.hoverX >= 0 && !G.ui.hoverValid && BuildReason()[0] &&
        !s_overNext) {
        snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s", BuildReason());
        G.ui.tooltipTimer = 0.05f;
    }

    if (G.eco.speed == 0) {
        const char* p = "PAUSED";
        float w = TextBoldW(p, 24);
        float py = s_requestBottom > 0 ? s_requestBottom + 8 : TOPBAR_H + 14;
        Rectangle pr = {GetScreenWidth() / 2.0f - w / 2 - 18, py, w + 36, 38};
        DrawRectangleRounded(pr, 0.5f, 8, (Color){20, 24, 38, 220});
        DrawRectangleRoundedLinesEx(pr, 0.5f, 8, 1.5f, COL_BORDER);
        TextBold(p, pr.x + 18, pr.y + 7, 24, COL_GOLD);
    }

    if (G.settings.showFps) {
        float py = GetScreenHeight() - TOOLBAR_H - 6 - 12 - 110 - 30.0f;
        Text(TextFormat("%d fps", GetFPS()), 18, py, 14, COL_DIM);
    }

    Tooltip();
    G.ui.mouseOverUI = s_overNext;
    Cursor();
}

/* ------------------------------------------------------------------ */
/* Title screen                                                         */
/* ------------------------------------------------------------------ */
void UiUpdateTitle(void) {
    s_titleT += GetFrameTime();
}

void UiDrawTitle(void) {
    s_overNext = false;
    s_clickConsumed = false;
    int W = GetScreenWidth(), H = GetScreenHeight();
    RenderSkyOnly((int)(s_titleT / 20) % 2 ? 4 : 3, s_titleT * 0.05f);
    DrawRectangleGradientV(0, 0, W, H, Fade(BLACK, 0.0f), Fade(BLACK, 0.55f));

    /* logo plate */
    const char* title = "TINYTOPIA";
    float fs = 72;
    float tw = MeasureTextEx(UiFont(), title, fs, 2).x;
    float bob = sinf(s_titleT * 2) * 4;
    Rectangle plate = {W / 2.0f - (tw + 96) / 2, H * 0.12f + bob, tw + 96, 104};
    DrawRectangleRounded((Rectangle){plate.x + 4, plate.y + 8, plate.width, plate.height}, 0.3f, 10,
                         Fade(BLACK, 0.4f));
    DrawRectangleRounded(plate, 0.3f, 10, (Color){178, 64, 54, 255});
    DrawRectangleRounded(
        (Rectangle){plate.x + 6, plate.y + 6, plate.width - 12, plate.height / 2 - 6}, 0.3f, 10,
        Fade(WHITE, 0.10f));
    DrawRectangleRoundedLinesEx(plate, 0.3f, 10, 3.0f, COL_BORDER);
    float ty = plate.y + plate.height / 2 - fs / 2;
    DrawTextEx(UiFont(), title, (Vector2){W / 2.0f - tw / 2 + 4, ty + 5}, fs, 2,
               Fade(BLACK, 0.45f));
    DrawTextEx(UiFont(), title, (Vector2){W / 2.0f - tw / 2, ty}, fs, 2, WHITE);
    float ry = plate.y - bob;
    const char* sub = "a cosy town & theme park tycoon";
    Text(sub, W / 2.0f - TextW(sub, 22) / 2, ry + 124, 22, COL_GOLD);

    /* new game card */
    Rectangle card = {W / 2.0f - 230, H * 0.42f, 460, 300};
    Panel(card);
    float x = card.x + 30, y = card.y + 26;
    Text("Town name", x, y, 18, COL_DIM);
    Rectangle nameR = {x, y + 24, card.width - 60, 44};
    Claim(nameR);
    DrawNinePatchTex(TexGet("ui/uipack/Extra/Default/input_rectangle.png"), nameR, 12, WHITE);

    if (Clicked(nameR)) {
        s_editingName = true;
    }

    DrawTextEx(UiFont(), G.titleName, (Vector2){nameR.x + 14, nameR.y + 11}, 22, 1,
               (Color){50, 50, 60, 255});
    if (s_editingName && fmodf(s_titleT, 1.0f) < 0.5f) {
        float cw = MeasureTextEx(UiFont(), G.titleName, 22, 1).x;
        DrawRectangle((int)(nameR.x + 16 + cw), (int)nameR.y + 10, 3, 24, DARKGRAY);
    }

    int key = GetCharPressed();

    while (key > 0) {
        size_t len = strlen(G.titleName);

        if (key >= 32 && key < 127 && len < 20) {
            G.titleName[len] = (char)key;
            G.titleName[len + 1] = 0;
            s_editingName = true;
        }

        key = GetCharPressed();
    }

    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) &&
        strlen(G.titleName) > 0) {
        G.titleName[strlen(G.titleName) - 1] = 0;
    }

    y += 84;
    Text("Town flag", x, y, 18, COL_DIM);

    if (IconButtonColor((Rectangle){x + 120, y - 8, 36, 40},
                        TexGet("ui/uipack/Grey/Default/arrow_basic_w.png"), false, NULL)) {
        s_flagIndex = (s_flagIndex + FLAG_COUNT - 1) % FLAG_COUNT;
    }

    DrawTextureEx(FlagTex(s_flagCodes[s_flagIndex]), (Vector2){x + 168, y - 14}, 0, 0.8f, WHITE);

    if (IconButtonColor((Rectangle){x + 230, y - 8, 36, 40},
                        TexGet("ui/uipack/Grey/Default/arrow_basic_e.png"), false, NULL)) {
        s_flagIndex = (s_flagIndex + 1) % FLAG_COUNT;
    }

    Text(s_flagCodes[s_flagIndex], x + 280, y, 18, COL_TEXT);
    y += 56;
    float bw = (card.width - 60 - 20) / 3;

    if (Button((Rectangle){x, y, bw, 50}, "New", Icon("plus"), false, "Start a fresh town") ||
        IsKeyPressed(KEY_ENTER)) {
        G.titleFlag = s_flagIndex;
        GameNew(G.titleName[0] ? G.titleName : "Tinytopia", s_flagCodes[s_flagIndex],
                (unsigned)GetRandomValue(1, 1 << 30));
        PlaySfx(SFX_FANFARE);
    }

    if (Button((Rectangle){x + bw + 10, y, bw, 50}, "Demo", Icon("star"), false,
               "Start with a pre-built showcase town")) {
        GameNew(G.titleName[0] ? G.titleName : "Tinytopia", s_flagCodes[s_flagIndex], 1234);
        GameBuildDemo();
        PlaySfx(SFX_FANFARE);
    }

    if (Button((Rectangle){x + 2 * (bw + 10), y, bw, 50}, "Load", Icon("import"), false,
               "Continue your saved town")) {
        if (!LoadGame("tinytopia.sav")) {
            PlaySfx(SFX_ERROR);
        }
    }

    y += 62;

    if (Button((Rectangle){card.x + card.width / 2 - 60, y, 120, 36}, "Quit", Icon("power"), false,
               NULL)) {
        G.requestQuit = true;
    }

    /* board-game style info badges */
    const char* badges[] = {"players_1", "duration", "ages_all", "luck"};
    const char* labels[] = {"1 mayor", "endless", "all ages", "a little luck"};
    float bx = W / 2.0f - 2 * 120;

    for (int i = 0; i < 4; i++) {
        Texture2D t = TexGet(TextFormat("ui/boardgame/%s.png", badges[i]));
        DrawTextureEx(t, (Vector2){bx + i * 120 + 30, H - 120.0f}, 0, 0.45f, Fade(WHITE, 0.85f));
        Text(labels[i], bx + i * 120 + 60 - TextW(labels[i], 15) / 2, H - 56.0f, 15, COL_DIM);
    }

    Texture2D enter = TexGet("ui/prompts/keyboard_enter.png");
    {
        const char* hint = "Press Enter for a new town";
        float a = 0.55f + 0.45f * sinf(s_titleT * 3);
        float ks = enter.id ? 32.0f / fmaxf(enter.width, enter.height) : 0;
        float kw = enter.id ? enter.width * ks + 10 : 0;
        float hw = kw + TextW(hint, 16);
        float hx = W / 2.0f - hw / 2, hy = card.y + card.height + 22;

        if (enter.id) {
            DrawTextureEx(enter, (Vector2){hx, hy + 8 - enter.height * ks / 2}, 0, ks,
                          Fade(WHITE, a));
        }

        Text(hint, hx + kw, hy, 16, Fade(COL_TEXT, a));
    }

    Text("Made with raylib + Kenney assets (CC0)", 12, H - 26.0f, 14, Fade(COL_DIM, 0.8f));
    Text(GAME_VERSION, W - 60.0f, H - 26.0f, 14, Fade(COL_DIM, 0.8f));
    Tooltip();
    G.ui.mouseOverUI = s_overNext;
    Cursor();
}
