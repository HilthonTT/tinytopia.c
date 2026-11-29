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
    W_MENU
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

static bool Hover(Rectangle r) {
    return CheckCollisionPointRec(Mouse(), r);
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
    DrawTextEx(UiFontNarrow(), t, (Vector2){x + 1, y + 1}, size, 1,
               Fade(BLACK, 0.45f * c.a / 255.0f));
    DrawTextEx(UiFontNarrow(), t, (Vector2){x, y}, size, 1, c);
}

static void TextBold(const char* t, float x, float y, float size, Color c) {
    DrawTextEx(UiFont(), t, (Vector2){x + 2, y + 2}, size, 1, Fade(BLACK, 0.5f));
    DrawTextEx(UiFont(), t, (Vector2){x, y}, size, 1, c);
}

static float TextW(const char* t, float size) {
    return MeasureTextEx(UiFontNarrow(), t, size, 1).x;
}

static void TextWrap(const char* t, Rectangle r, float size, Color c) {
    char line[256] = {0};
    float y = r.y;
    const char* p = t;

    while (*p && y < r.y + r.height) {
        int n = 0, lastSpace = -1;

        while (p[n] && p[n] != '\n') {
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
        memcpy(line, p, take);
        line[take] = 0;
        Text(line, r.x, y, size, c);
        y += size + 2;
        p += take;

        while (*p == ' ' || *p == '\n') {
            p++;
        }
    }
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

static void PixelPanel(Rectangle r, int tile, Color tint) {
    Claim(r);
    Texture2D t = TexGet(TextFormat("ui/pixel/Thick outline/tile_%04d.png", tile));
    DrawNinePatchTex(t, r, 5, tint);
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
    Color tc = active ? (Color){70, 50, 10, 255} : (hov ? WHITE : (Color){60, 60, 70, 255});
    float x = d.x + 8;

    if (icon.id) {
        float s = (d.height - 14) / (float)icon.height;
        DrawTextureEx(
            icon,
            (Vector2){label && label[0] ? x : d.x + d.width / 2 - icon.width * s / 2, d.y + 5}, 0,
            s,
            label && label[0]
                ? tc
                : (active ? (Color){70, 50, 10, 255} : (hov ? WHITE : (Color){70, 70, 80, 255})));
        x += icon.width * s + 6;
    }

    if (label && label[0]) {
        float fs = fminf(20, d.height * 0.5f);
        float tw = TextW(label, fs);
        float tx = icon.id ? x : d.x + d.width / 2 - tw / 2;
        DrawTextEx(UiFontNarrow(), label, (Vector2){tx, d.y + d.height / 2 - fs / 2 - 2}, fs, 1,
                   tc);
    }

    if (hov && tip) {
        snprintf(G.ui.tooltip, sizeof(G.ui.tooltip), "%s", tip);
        G.ui.tooltipTimer = 0.1f;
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
        snprintf(G.ui.tooltip, sizeof(G.ui.tooltip), "%s", tip);
        G.ui.tooltipTimer = 0.1f;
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

/* RPG-pack progress bar */
static void Bar(Rectangle r, float v, const char* color) {
    v = Clamp01(v);
    Texture2D bl = TexGet("ui/rpg/barBack_horizontalLeft.png"),
              bm = TexGet("ui/rpg/barBack_horizontalMid.png"),
              br = TexGet("ui/rpg/barBack_horizontalRight.png");
    float s = r.height / (float)bm.height;

    if (bm.id == 0) {
        DrawRectangleRec(r, DARKGRAY);
        DrawRectangle((int)r.x, (int)r.y, (int)(r.width * v), (int)r.height, GREEN);
        return;
    }

    float capW = bl.width * s;
    DrawTextureEx(bl, (Vector2){r.x, r.y}, 0, s, WHITE);
    DrawTexturePro(bm, (Rectangle){0, 0, (float)bm.width, (float)bm.height},
                   (Rectangle){r.x + capW, r.y, r.width - 2 * capW, r.height}, (Vector2){0}, 0,
                   WHITE);
    DrawTextureEx(br, (Vector2){r.x + r.width - capW, r.y}, 0, s, WHITE);

    if (v <= 0.01f) {
        return;
    }

    Texture2D fl = TexGet(TextFormat("ui/rpg/bar%s_horizontalLeft.png", color));
    Texture2D fm = TexGet(TextFormat("ui/rpg/bar%s_horizontalMid.png", color));
    Texture2D fr = TexGet(TextFormat("ui/rpg/bar%s_horizontalRight.png", color));

    if (fm.id == 0) {
        fm = TexGet(TextFormat("ui/rpg/bar%s_horizontal%s.png", color, color));
    }

    float fw = (r.width) * v;
    DrawTextureEx(fl, (Vector2){r.x, r.y}, 0, s, WHITE);

    if (fw > 2 * capW) {
        DrawTexturePro(fm, (Rectangle){0, 0, (float)fm.width, (float)fm.height},
                       (Rectangle){r.x + capW, r.y, fw - 2 * capW, r.height}, (Vector2){0}, 0,
                       WHITE);
    }

    DrawTextureEx(fr, (Vector2){r.x + fmaxf(capW, fw - capW), r.y}, 0, s, WHITE);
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
static void TopBar(void) {
    int W = GetScreenWidth();
    Rectangle bar = {6, 6, (float)W - 12, 60};
    Panel(bar);
    float x = 22;
    Texture2D flag = FlagTex(G.eco.flag);

    if (flag.id) {
        DrawTextureEx(flag, (Vector2){x, 14}, 0, 0.66f, WHITE);
    }

    x += 50;
    TextBold(G.eco.townName, x, 15, 22, COL_GOLD);
    Texture2D rk = RankTex(TownRank());
    float nameW = MeasureTextEx(UiFont(), G.eco.townName, 22, 1).x;
    DrawTextureEx(rk, (Vector2){x + nameW + 6, 12}, 0, 0.55f, WHITE);
    Text(RankName(TownRank()), x, 40, 16, COL_DIM);
    x += fmaxf(nameW + 50, 150);

    /* money */
    Texture2D money = TexGet("ui/mobile/icon_money.png");
    DrawTextureEx(money, (Vector2){x, 16}, 0, 0.5f, COL_GOLD);
    Text(FmtMoney(G.eco.money), x + 38, 14, 24, G.eco.money < 0 ? COL_BAD : COL_TEXT);
    float net = G.eco.incomeYesterday - G.eco.expensesYesterday;
    Text(TextFormat("%s%s/day", net >= 0 ? "+" : "", FmtMoney(net)), x + 38, 40, 15,
         net >= 0 ? COL_GOOD : COL_BAD);
    Rectangle mr = {x, 10, 140, 50};

    if (Hover(mr)) {
        snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "Treasury. Today: +%s income, -%s spent.",
                 FmtMoney(G.eco.incomeToday), FmtMoney(G.eco.expensesToday));
        G.ui.tooltipTimer = 0.1f;
    }

    x += 150;

    /* population */
    Texture2D pop = TexGet("ui/boardgame/players.png");
    DrawTextureEx(pop, (Vector2){x, 12}, 0, 0.32f, WHITE);
    Text(TextFormat("%d", G.eco.population), x + 46, 14, 24, COL_TEXT);
    Text(TextFormat("%d free homes", G.eco.housingTotal - G.eco.population > 0
                                         ? G.eco.housingTotal - G.eco.population
                                         : 0),
         x + 46, 40, 15, COL_DIM);
    x += 190;

    /* happiness */
    Texture2D face = EmoteTex(MoodEmote(G.eco.avgHappiness));
    DrawTextureEx(face, (Vector2){x, 14}, 0, 0.95f, WHITE);
    Text(TextFormat("%d%%", (int)G.eco.avgHappiness), x + 38, 14, 24,
         G.eco.avgHappiness > 60 ? COL_GOOD : (G.eco.avgHappiness > 35 ? COL_GOLD : COL_BAD));
    Text(TextFormat("Rating %d", (int)G.eco.rating), x + 38, 40, 15, COL_DIM);
    x += 140;

    /* date & time */
    Texture2D clock = TexGet("ui/boardgame/duration.png");
    DrawTextureEx(clock, (Vector2){x, 12}, 0, 0.32f, WHITE);
    int h = (int)(G.eco.minuteOfDay / 60), m = (int)fmodf(G.eco.minuteOfDay, 60);
    Text(TextFormat("%02d:%02d", h, m), x + 46, 14, 24,
         IsNight() ? (Color){160, 180, 255, 255} : COL_TEXT);
    Text(TextFormat("Day %d  %s", G.eco.dayIndex + 1, SeasonName(G.season)), x + 46, 40, 15,
         COL_DIM);
    x += 170;

    /* speed */
    const char* icons[4] = {"pause", "forward", "fastForward", "next"};
    const char* tips[4] = {"Pause (Space)", "Normal speed (1)", "Fast (2)", "Fastest (3)"};

    for (int i = 0; i < 4; i++) {
        if (IconButton((Rectangle){x + i * 44, 14, 40, 42}, Icon(icons[i]), G.eco.speed == i,
                       tips[i])) {
            G.eco.speed = i;
        }
    }

    x += 184;

    /* right side buttons */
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
    };

    float rx = W - 22 - 44;

    for (int i = 0; i < 5; i++) {
        if (rx < x) {
            break;
        }

        if (IconButton((Rectangle){rx, 14, 40, 42}, Icon(rb[i].icon), s_window == rb[i].win,
                       rb[i].tip)) {
            s_window = s_window == rb[i].win ? W_NONE : rb[i].win;
            PlaySfx(s_window ? SFX_OPEN : SFX_CLOSE);
        }

        rx -= 46;
    }

    if (rx > x) {
        static const char* ovNames[] = {"Beauty", "Pollution", "Fire cover", "Health cover",
                                        "Police cover"};
        if (IconButton((Rectangle){rx, 14, 40, 42}, Icon("contrast"), G.ui.overlay,
                       "Data overlay (O): beauty, pollution, services")) {
            if (!G.ui.overlay) {
                G.ui.overlay = true;
                G.ui.overlayType = 0;
            } else if (++G.ui.overlayType > 4) {
                G.ui.overlay = false;
            }
        }

        if (G.ui.overlay) {
            Text(ovNames[G.ui.overlayType], rx - 10, 66, 16, COL_GOLD);
        }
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

static bool Card(Rectangle r, Texture2D tex, const char* name, const char* sub, bool active,
                 bool locked) {
    Claim(r);
    bool hov = Hover(r);
    DrawNinePatchTex(TexGet(active ? "ui/uipack/Yellow/Default/button_square_depth_flat.png"
                                   : (hov ? "ui/uipack/Blue/Default/button_square_depth_flat.png"
                                          : "ui/uipack/Grey/Default/button_square_depth_flat.png")),
                     r, 10, WHITE);
    if (tex.id) {
        float s = fminf((r.width - 16) / tex.width, (r.height - 40) / tex.height);
        DrawTextureEx(tex, (Vector2){r.x + r.width / 2 - tex.width * s / 2, r.y + 5}, 0, s,
                      locked ? Fade(BLACK, 0.5f) : WHITE);
    }

    if (locked) {
        DrawTextureEx(Icon("locked"), (Vector2){r.x + r.width / 2 - 15, r.y + 14}, 0, 0.3f, WHITE);
    }

    Color tc = active ? (Color){70, 50, 10, 255} : (hov ? WHITE : (Color){50, 52, 64, 255});
    float fs = 13;
    char nm[24];
    snprintf(nm, sizeof nm, "%s", name);

    while (TextW(nm, fs) > r.width - 6 && strlen(nm) > 3) {
        nm[strlen(nm) - 1] = 0;
    }

    DrawTextEx(UiFontNarrow(), nm,
               (Vector2){r.x + r.width / 2 - TextW(nm, fs) / 2, r.y + r.height - 34}, fs, 1, tc);
    if (sub) {
        DrawTextEx(UiFontNarrow(), sub,
                   (Vector2){r.x + r.width / 2 - TextW(sub, fs) / 2, r.y + r.height - 20}, fs, 1,
                   active ? tc : (hov ? COL_GOLD : (Color){30, 110, 40, 255}));
    }

    if (Clicked(r)) {
        return true;
    }

    return false;
}

static void Toolbar(void) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    float th = 132;
    Rectangle panel = {6, H - th - 6, (float)W - 12 - 200, th};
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

    float tx = panel.x + 14, ty = panel.y + 10;

    for (int i = 0; i < CAT_COUNT; i++) {
        Texture2D ic = tabs[i].preview ? PreviewGet(tabs[i].icon) : Icon(tabs[i].icon);
        Rectangle r = {tx + i * 46, ty, 42, 38};

        if (IconButtonEx(r, ic, G.ui.tab == tabs[i].c, CategoryName(tabs[i].c), !tabs[i].preview)) {
            G.ui.tab = tabs[i].c;
            PlaySfx(SFX_SWITCH);
        }
    }

    Text(CategoryName(G.ui.tab), tx + CAT_COUNT * 46 + 8, ty + 8, 20, COL_GOLD);

    if (G.ui.tool != TOOL_SELECT) {
        Rectangle cr = {tx + CAT_COUNT * 46 + 120, ty, 120, 38};

        if (Button(cr, "Cancel", Icon("cross"), false, "Back to select tool (Esc / right-click)")) {
            SelectTool(TOOL_SELECT, -1);
        }
        /* pixel key prompts: [R] rotate  [Esc] cancel */
        float hx = cr.x + 134;

        if (G.ui.tool == TOOL_BUILD) {
            DrawTextureEx(TexGet("ui/prompts-pixel/tile_0088.png"), (Vector2){hx, ty + 3}, 0, 2.0f,
                          WHITE);
            Text("rotate", hx + 36, ty + 10, 16, COL_DIM);
            hx += 124;
        }

        DrawTextureEx(TexGet("ui/prompts-pixel/tile_0017.png"), (Vector2){hx, ty + 3}, 0, 2.0f,
                      WHITE);
        Text("cancel", hx + 36, ty + 10, 16, COL_DIM);
    }

    /* cards */
    float cx = panel.x + 14, cy = panel.y + 54, cw = 72, ch = 72;
    float maxX = panel.x + panel.width - 14;

    if (G.ui.tab == CAT_ROADS) {
        struct {
            const char *name, *prev, *sub;
            ToolType t;
            int brush;
            const char* tip;
        } it[] = {
            {"Road", "roads/road-straight", "$25/tile", TOOL_ROAD, 0,
             "Roads: cars drive here, people walk on the sidewalks. Drag to "
             "build."},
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
            Rectangle r = {cx + i * (cw + 6), cy, cw, ch};
            bool act = G.ui.tool == it[i].t &&
                       (it[i].t != TOOL_TERRAIN || G.ui.terrainBrush == it[i].brush);
            if (Hover(r)) {
                snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s", it[i].tip);
                G.ui.tooltipTimer = 0.1f;
            }

            if (Card(r, PreviewGet(it[i].prev), it[i].name, it[i].sub, act, false)) {
                SelectTool(it[i].t, -1);
                G.ui.terrainBrush = it[i].brush;
            }
        }

        return;
    }

    if (G.ui.tab == CAT_CATALOG) {
        int packs = CatalogPackCount();

        if (IconButtonColor((Rectangle){cx, cy + 14, 32, 40},
                            TexGet("ui/uipack/Grey/Default/arrow_basic_w.png"), false,
                            "Previous pack")) {
            G.ui.catalogPack = (G.ui.catalogPack + packs - 1) % packs;
            G.ui.catalogPage = 0;
        }

        const char* title = CatalogPackTitle(G.ui.catalogPack);
        Text(title, cx + 40, cy + 10, 16, COL_GOLD);
        int count = CatalogModelCount(G.ui.catalogPack);
        int perPage = (int)((maxX - (cx + 180) - 40) / (cw + 6));

        if (perPage < 1) {
            perPage = 1;
        }

        int pages = (count + perPage - 1) / perPage;
        Text(TextFormat("%d models  %d/%d", count, G.ui.catalogPage + 1, pages > 0 ? pages : 1),
             cx + 40, cy + 32, 13, COL_DIM);
        if (IconButtonColor((Rectangle){cx + 140, cy + 14, 32, 40},
                            TexGet("ui/uipack/Grey/Default/arrow_basic_e.png"), false,
                            "Next pack")) {
            G.ui.catalogPack = (G.ui.catalogPack + 1) % packs;
            G.ui.catalogPage = 0;
        }

        float gx = cx + 180;

        if (IconButtonColor((Rectangle){gx, cy + 14, 28, 40},
                            TexGet("ui/uipack/Blue/Default/arrow_decorative_w_small.png"), false,
                            "Previous page")) {
            G.ui.catalogPage =
                G.ui.catalogPage > 0 ? G.ui.catalogPage - 1 : (pages > 0 ? pages - 1 : 0);
        }

        gx += 34;

        for (int i = 0; i < perPage; i++) {
            int mi = G.ui.catalogPage * perPage + i;

            if (mi >= count) {
                break;
            }

            const char* path = CatalogModelPath(G.ui.catalogPack, mi);
            Rectangle r = {gx + i * (cw + 6), cy, cw, ch};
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
                snprintf(G.ui.tooltip, sizeof G.ui.tooltip,
                         "%s\nDecoration ($10). Any model from any pack!", path);
                G.ui.tooltipTimer = 0.1f;
            }

            if (Card(r, PreviewGet(path), nm, "$10", act, false)) {
                int d = DefCatalog(path);

                if (d >= 0) {
                    SelectTool(TOOL_BUILD, d);
                }
            }
        }

        if (IconButtonColor((Rectangle){gx + perPage * (cw + 6), cy + 14, 28, 40},
                            TexGet("ui/uipack/Blue/Default/arrow_decorative_e_small.png"), false,
                            "Next page")) {
            G.ui.catalogPage = pages > 0 ? (G.ui.catalogPage + 1) % pages : 0;
        }

        return;
    }
    /* regular categories */
    static float scroll[CAT_COUNT];
    int idx = 0;
    int items[256], n = 0;

    for (int i = 0; i < DEF_COUNT && n < 256; i++) {
        if (DEFS[i].cat == G.ui.tab) {
            items[n++] = i;
        }
    }

    int fit = (int)((maxX - cx) / (cw + 6));

    if (n > fit && Hover(panel)) {
        scroll[G.ui.tab] -= GetMouseWheelMove() * 2;
    }

    scroll[G.ui.tab] = Clamp(scroll[G.ui.tab], 0, (float)(n > fit ? n - fit : 0));
    int start = (int)scroll[G.ui.tab];

    for (int k = start; k < n; k++) {
        int di = items[k];
        const BuildingDef* d = &DEFS[di];
        Rectangle r = {cx + idx * (cw + 6), cy, cw, ch};

        if (r.x + r.width > maxX) {
            break;
        }

        bool locked = d->unlockPop > G.eco.population;
        bool act = G.ui.tool == TOOL_BUILD && G.ui.buildDef == di;

        if (Hover(r)) {
            DefTooltip(di);
        }

        if (Card(r, PreviewGet(d->preview ? d->preview : (d->variantCount ? d->variants[0] : "")),
                 d->name, FmtMoney((float)d->cost), act, locked)) {
            if (locked) {
                PlaySfx(SFX_ERROR);
                Notify(TextFormat("%s unlocks at %d citizens.", d->name, d->unlockPop),
                       EMO_QUESTION, ORANGE, -1, -1);
            } else {
                SelectTool(TOOL_BUILD, di);
            }
        }

        idx++;
    }

    if (n > fit) {
        Text(TextFormat("scroll %d/%d", start + 1, n - fit + 1), maxX - 90, panel.y + 14, 13,
             COL_DIM);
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
    float size = 190;
    Rectangle r = {W - size - 6, H - size - 6, size, size};
    s_minimapTimer -= GetFrameTime();

    if (s_minimapTimer <= 0) {
        BeginTextureMode(s_minimap);
        ClearBackground(BLANK);

        for (int x = 0; x < MAP_W; x++) {
            for (int z = 0; z < MAP_H; z++) {
                DrawRectangle(x * 3, z * 3, 3, 3, MiniColor(x, z));
            }
        }

        for (int i = 0; i < MAX_CITIZENS; i++) {
            Citizen* c = &G.citizens[i];

            if (!c->alive || c->state == CS_HOME || c->state == CS_INSIDE) {
                continue;
            }

            DrawRectangle((int)(c->pos.x * 3) - 1, (int)(c->pos.z * 3) - 1, 2, 2,
                          c->npc == 1 ? RED : WHITE);
        }

        EndTextureMode();
        s_minimapTimer = 0.5f;
    }

    Panel(r);
    Rectangle inner = {r.x + 12, r.y + 12, r.width - 24, r.height - 24};
    DrawTexturePro(
        s_minimap.texture,
        (Rectangle){0, 0, (float)s_minimap.texture.width, -(float)s_minimap.texture.height}, inner,
        (Vector2){0}, 0, WHITE);
    /* camera marker */
    float sx = inner.width / MAP_W, sz = inner.height / MAP_H;
    Vector2 cp = {inner.x + G.rig.target.x * sx, inner.y + G.rig.target.z * sz};
    DrawCircleLinesV(cp, G.rig.dist * sx * 0.8f, Fade(WHITE, 0.9f));
    float yr = G.rig.yaw * DEG2RAD;
    DrawLineEx(cp, (Vector2){cp.x - sinf(yr) * 12, cp.y - cosf(yr) * 12}, 2, YELLOW);

    /* compass (pixel tiles N/E/S/W) */
    Texture2D N = TexGet("ui/pixel/Thick outline/tile_0123.png");
    DrawTextureEx(N, (Vector2){inner.x + inner.width / 2 - 8, r.y - 6}, 0, 1.0f, WHITE);

    if (Hover(inner) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        Vector2 m = Mouse();
        G.rig.target.x = (m.x - inner.x) / sx;
        G.rig.target.z = (m.y - inner.y) / sz;
        s_clickConsumed = true;
    }
}

/* ------------------------------------------------------------------ */
/* On-screen camera pad (mobile controls pack)                          */
/* ------------------------------------------------------------------ */
static void CameraPad(void) {
    int H = GetScreenHeight();
    float x = 14, y = H - 132 - 6 - 130;
    Rectangle area = {x, y, 200, 120};
    Texture2D dpad = TexGet("ui/mobile/dpad.png");
    float s = 110.0f / (dpad.width ? dpad.width : 110);
    Rectangle dr = {x, y + 5, dpad.width * s, dpad.height * s};
    Claim(dr);
    DrawTextureEx(dpad, (Vector2){dr.x, dr.y}, 0, s, Fade(WHITE, Hover(dr) ? 0.95f : 0.7f));

    if (Hover(dr) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        Vector2 m = Mouse();
        float cx = dr.x + dr.width / 2, cy = dr.y + dr.height / 2;
        float dx = (m.x - cx) / (dr.width / 2), dy = (m.y - cy) / (dr.height / 2);
        float yr = G.rig.yaw * DEG2RAD;
        Vector3 fwd = {-sinf(yr), 0, -cosf(yr)}, right = {cosf(yr), 0, -sinf(yr)};
        float sp = G.rig.dist * GetFrameTime() * 1.2f;
        G.rig.target = Vector3Add(G.rig.target, Vector3Scale(right, dx * sp));
        G.rig.target = Vector3Add(G.rig.target, Vector3Scale(fwd, -dy * sp));
        s_clickConsumed = true;
    }

    float bx = x + 122;

    if (IconButton((Rectangle){bx, y + 4, 34, 34}, TexGet("ui/mobile/icon_arrow_rotate.png"), false,
                   "Rotate (Q/E)")) {
        G.rig.targetYaw += 45;
    }

    if (IconButton((Rectangle){bx + 38, y + 4, 34, 34}, TexGet("ui/mobile/icon_size_larger.png"),
                   false, "Zoom in (wheel / +)")) {
        G.rig.targetDist = Clamp(G.rig.targetDist * 0.8f, 4, 60);
    }

    if (IconButton((Rectangle){bx + 38, y + 42, 34, 34}, TexGet("ui/mobile/icon_size_smaller.png"),
                   false, "Zoom out (wheel / -)")) {
        G.rig.targetDist = Clamp(G.rig.targetDist * 1.25f, 4, 60);
    }

    if (IconButton((Rectangle){bx, y + 42, 34, 34}, TexGet("ui/mobile/icon_crosshair.png"), false,
                   "Jump to town hall (H)")) {
        for (int i = 0; i < G.buildingCount; i++) {
            if (G.buildings[i].alive && strcmp(DEFS[G.buildings[i].def].id, "townhall") == 0) {
                CameraFocus(BuildingCenter(&G.buildings[i]));
            }
        }
    }

    (void)area;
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
        float w = fminf(640, TextW(n->text, 15) + 70);
        Rectangle r = {10 - (1 - Clamp01((8 - n->timer) * 4)) * 60, y, w, 40};
        Claim(r);
        PixelPanel(r, 10, Fade(WHITE, a));
        DrawRectangle((int)r.x + 4, (int)r.y + 4, 4, 32, Fade(n->color, a));
        Texture2D e = EmoteTex((Emote)n->icon);
        DrawTextureEx(e, (Vector2){r.x + 12, r.y + 4}, 0, 0.85f, Fade(WHITE, a));
        BeginScissorMode((int)r.x, (int)r.y, (int)r.width - 8, (int)r.height);
        DrawTextEx(UiFontNarrow(), n->text, (Vector2){r.x + 48, r.y + 12}, 15, 1,
                   Fade((Color){70, 45, 25, 255}, a));
        EndScissorMode();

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
static void CitizenInspector(void) {
    int ci = G.ui.selectedCitizen;
    Citizen* c = &G.citizens[ci];

    if (!c->alive) {
        G.ui.selectedCitizen = -1;
        return;
    }

    int W = GetScreenWidth();
    Rectangle r = {W - 356, 78, 350, 520};
    Parchment(r);
    Color ink = (Color){80, 55, 35, 255};
    float x = r.x + 18, y = r.y + 16;
    Texture2D flag = FlagTex(c->flag);
    DrawTextureEx(flag, (Vector2){x, y}, 0, 0.5f, WHITE);
    DrawTextEx(UiFont(), c->name, (Vector2){x + 40, y + 2}, 20, 1, ink);

    if (IconButton((Rectangle){r.x + r.width - 44, r.y + 10, 32, 32}, Icon("cross"), false,
                   "Close")) {
        G.ui.selectedCitizen = -1;
        s_followCitizen = false;
        return;
    }

    if (IconButton((Rectangle){r.x + r.width - 80, r.y + 10, 32, 32}, Icon("target"),
                   s_followCitizen, "Follow with camera")) {
        s_followCitizen = !s_followCitizen;
    }

    y += 34;
    const char* kind =
        c->npc == 1
            ? "Raider"
            : (c->npc == 2
                   ? "Tourist"
                   : (c->age < 16
                          ? "Child"
                          : (c->age >= 67 ? "Retired" : (c->job >= 0 ? "Worker" : "Unemployed"))));
    DrawTextEx(UiFontNarrow(), TextFormat("Age %d  -  %s  -  %s", (int)c->age, kind, c->flag),
               (Vector2){x, y}, 16, 1, ink);
    y += 22;
    DrawTextEx(UiFontNarrow(),
               TextFormat("%s, %s", TraitName(c->traits[0]), TraitName(c->traits[1])),
               (Vector2){x, y}, 16, 1, (Color){40, 90, 140, 255});
    Rectangle tr = {x, y, 300, 18};

    if (Hover(tr)) {
        snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s: %s\n%s: %s", TraitName(c->traits[0]),
                 TraitDesc(c->traits[0]), TraitName(c->traits[1]), TraitDesc(c->traits[1]));
        G.ui.tooltipTimer = 0.1f;
    }

    y += 26;

    /* mood */
    DrawTextureEx(EmoteTex(MoodEmote(c->happiness)), (Vector2){x, y - 4}, 0, 0.9f, WHITE);
    DrawTextEx(UiFontNarrow(), TextFormat("Happiness %d%%", (int)c->happiness),
               (Vector2){x + 36, y}, 17, 1, ink);
    Bar((Rectangle){x + 196, y + 2, 116, 18}, c->happiness / 100, NeedBarColor(c->happiness));
    y += 30;

    for (int n = 0; n < NEED_COUNT; n++) {
        DrawTextEx(UiFontNarrow(), NeedName((NeedType)n), (Vector2){x, y}, 15, 1, ink);
        Bar((Rectangle){x + 90, y + 1, 220, 15}, c->needs[n] / 100, NeedBarColor(c->needs[n]));
        y += 21;
    }

    y += 4;
    DrawTextEx(UiFontNarrow(), TextFormat("Wallet: %s", FmtMoney(c->money)), (Vector2){x, y}, 16, 1,
               ink);
    y += 20;
    DrawTextEx(
        UiFontNarrow(),
        TextFormat("Doing: %s%s", ActivityName(c->act), c->state == CS_WALKING ? " (walking)" : ""),
        (Vector2){x, y}, 16, 1, ink);
    y += 20;

    if (c->target >= 0 && G.buildings[c->target].alive && c->state != CS_IDLE) {
        DrawTextEx(UiFontNarrow(), TextFormat("At/To: %s", G.buildings[c->target].name),
                   (Vector2){x, y}, 15, 1, ink);
        y += 19;
    }

    DrawTextEx(UiFontNarrow(),
               TextFormat("Home: %s", c->home >= 0 ? G.buildings[c->home].name : "none"),
               (Vector2){x, y}, 15, 1, ink);
    y += 19;
    DrawTextEx(UiFontNarrow(),
               TextFormat("Job: %s", c->job >= 0 ? G.buildings[c->job].name : "none"),
               (Vector2){x, y}, 15, 1, ink);
    y += 19;

    if (c->partner >= 0) {
        DrawTextureEx(EmoteTex(EMO_HEART), (Vector2){x, y - 3}, 0, 0.55f, WHITE);
        Rectangle pr = {x + 22, y, 260, 18};
        DrawTextEx(UiFontNarrow(), TextFormat("Partner: %s", G.citizens[c->partner].name),
                   (Vector2){pr.x, pr.y}, 15, 1, (Color){170, 50, 90, 255});
        if (Clicked(pr)) {
            G.ui.selectedCitizen = c->partner;
        }

        y += 19;
    }

    if (c->friendCount > 0) {
        DrawTextEx(UiFontNarrow(), "Friends:", (Vector2){x, y}, 15, 1, ink);
        float fx = x + 62;

        for (int f = 0; f < c->friendCount; f++) {
            Citizen* o = &G.citizens[c->friends[f]];

            if (!o->alive) {
                continue;
            }

            const char* first = o->name;
            char nm[16];
            int k = 0;

            while (first[k] && first[k] != ' ' && k < 15) {
                nm[k] = first[k];
                k++;
            }

            nm[k] = 0;
            Rectangle fr = {fx, y, TextW(nm, 15) + 8, 18};
            DrawTextEx(UiFontNarrow(), nm, (Vector2){fx, y}, 15, 1,
                       Hover(fr) ? (Color){30, 120, 200, 255} : (Color){40, 90, 140, 255});
            if (Clicked(fr)) {
                G.ui.selectedCitizen = c->friends[f];
            }

            fx += fr.width;
        }

        y += 19;
    }

    if (c->pet >= 0) {
        DrawTextEx(UiFontNarrow(), "Has a pet companion", (Vector2){x, y}, 15, 1, ink);
        y += 19;
    }

    if (c->sickness > 0) {
        DrawTextEx(UiFontNarrow(), "Feeling sick", (Vector2){x, y}, 15, 1,
                   (Color){160, 40, 40, 255});
        y += 19;
    }
    /* thought bubble */
    if (c->thoughtTimer > 0 && c->thought[0]) {
        Rectangle tb = {r.x + 12, r.y + r.height - 62, r.width - 24, 48};
        PixelPanel(tb, 7, WHITE);
        DrawTextureEx(EmoteTex(c->emote != EMO_NONE ? c->emote : EMO_IDEA),
                      (Vector2){tb.x + 6, tb.y + 6}, 0, 0.9f, WHITE);
        TextWrap(TextFormat("\"%s\"", c->thought),
                 (Rectangle){tb.x + 44, tb.y + 6, tb.width - 52, 40}, 15, (Color){60, 45, 30, 255});
    }

    if (s_followCitizen && c->state != CS_HOME && c->state != CS_INSIDE) {
        G.rig.target = Vector3Lerp(G.rig.target, c->pos, Clamp01(GetFrameTime() * 4));
    }
}

static void BuildingInspector(void) {
    int bi = G.ui.selectedBuilding;
    Building* b = &G.buildings[bi];

    if (!b->alive) {
        G.ui.selectedBuilding = -1;
        return;
    }

    const BuildingDef* d = &DEFS[b->def];
    int W = GetScreenWidth();
    bool home = d->kind == KIND_HOME;
    Rectangle r = {W - 356, 78, 350, home ? 470.0f : 380.0f};
    Parchment(r);
    Color ink = (Color){80, 55, 35, 255};
    float x = r.x + 18, y = r.y + 16;
    Texture2D pv =
        PreviewGet(d->preview ? d->preview
                              : (d->variantCount ? d->variants[b->variant % d->variantCount] : ""));
    if (d->variantCount && !d->partCount) {
        pv = PreviewGet(d->variants[b->variant % d->variantCount]);
    }

    DrawTextureEx(pv, (Vector2){x, y}, 0, 1.0f, WHITE);
    DrawTextEx(UiFont(), b->name, (Vector2){x + 74, y + 4}, 17, 1, ink);
    DrawTextEx(UiFontNarrow(), d->name, (Vector2){x + 74, y + 28}, 15, 1,
               (Color){120, 90, 60, 255});
    if (IconButton((Rectangle){r.x + r.width - 44, r.y + 10, 32, 32}, Icon("cross"), false,
                   "Close")) {
        G.ui.selectedBuilding = -1;
        return;
    }

    y += 72;
    const char* status =
        b->onFire > 0
            ? "ON FIRE!"
            : (b->built < 1 ? TextFormat("Under construction %d%%", (int)(b->built * 100))
                            : ((b->entX < 0 && d->kind != KIND_DECOR && d->kind != KIND_ENERGY)
                                   ? "No road access!"
                                   : "Operating"));
    Color sc = b->onFire > 0 || (b->entX < 0 && d->kind != KIND_DECOR && d->kind != KIND_ENERGY)
                   ? (Color){180, 40, 30, 255}
                   : (Color){40, 120, 50, 255};
    DrawTextEx(UiFontNarrow(), status, (Vector2){x, y}, 17, 1, sc);
    y += 24;
    TextWrap(d->desc ? d->desc : "", (Rectangle){x, y, r.width - 36, 40}, 14,
             (Color){110, 85, 60, 255});
    y += 42;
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

    if (home) {
        DrawTextEx(UiFontNarrow(), TextFormat("Residents: %d / %d", res, d->capacity),
                   (Vector2){x, y}, 16, 1, ink);
        y += 22;
    }

    if (d->jobs) {
        DrawTextEx(UiFontNarrow(), TextFormat("Staff: %d / %d", staff, d->jobs), (Vector2){x, y},
                   16, 1, ink);
        Bar((Rectangle){x + 150, y + 1, 150, 16}, staff / (float)d->jobs, "Blue");
        y += 22;
    }

    if (d->kind == KIND_SHOP || d->kind == KIND_VENUE) {
        DrawTextEx(UiFontNarrow(), TextFormat("Visitors now: %d / %d", b->visitors, d->capacity),
                   (Vector2){x, y}, 16, 1, ink);
        y += 22;
        DrawTextEx(UiFontNarrow(),
                   TextFormat("Ticket: %s   Visits today: %d",
                              FmtMoney(d->price * G.eco.priceLevel), b->visitsToday),
                   (Vector2){x, y}, 16, 1, ink);
        y += 22;
        DrawTextEx(UiFontNarrow(), "Rating", (Vector2){x, y}, 16, 1, ink);
        Bar((Rectangle){x + 150, y + 1, 150, 16}, b->rating / 100, NeedBarColor(b->rating));
        y += 22;
    }

    if (d->kind == KIND_WORK || d->kind == KIND_ENERGY || d->kind == KIND_SHOP ||
        d->kind == KIND_VENUE) {
        DrawTextEx(UiFontNarrow(),
                   TextFormat("Revenue today: %s  (total %s)", FmtMoney(b->revenueToday),
                              FmtMoney(b->revenueTotal)),
                   (Vector2){x, y}, 16, 1, ink);
        y += 22;
    }

    if (d->kind == KIND_CEMETERY) {
        DrawTextEx(UiFontNarrow(), TextFormat("Resting here: %d / %d", b->residents, d->capacity),
                   (Vector2){x, y}, 16, 1, ink);
        y += 22;
    }

    if (d->upkeep) {
        DrawTextEx(UiFontNarrow(), TextFormat("Upkeep: %s/day", FmtMoney((float)d->upkeep)),
                   (Vector2){x, y}, 16, 1, ink);
        y += 22;
    }

    if (home) {
        float rx = x;

        for (int i = 0; i < MAX_CITIZENS && y < r.y + r.height - 60; i++) {
            Citizen* c = &G.citizens[i];

            if (!c->alive || c->home != bi || c->npc) {
                continue;
            }

            Rectangle cr = {rx, y, 150, 20};
            DrawTextureEx(EmoteTex(MoodEmote(c->happiness)), (Vector2){rx, y - 2}, 0, 0.55f, WHITE);
            DrawTextEx(UiFontNarrow(), c->name, (Vector2){rx + 22, y}, 15, 1,
                       Hover(cr) ? (Color){30, 120, 200, 255} : ink);
            if (Clicked(cr)) {
                G.ui.selectedCitizen = i;
                G.ui.selectedBuilding = -1;
                return;
            }

            if (rx > x) {
                rx = x;
                y += 21;
            } else {
                rx += 155;
            }
        }

        if (rx > x) {
            y += 21;
        }
    }

    Rectangle br = {r.x + 18, r.y + r.height - 52, 150, 38};

    if (strcmp(d->id, "townhall") != 0 &&
        Button(br, "Demolish", Icon("trashcan"), false, "Remove this building (40% refund)")) {
        RemoveBuilding(bi, true);
        PlaySfx(SFX_DEMOLISH);
        return;
    }

    if (Button((Rectangle){r.x + 180, r.y + r.height - 52, 150, 38}, "Focus", Icon("zoom"), false,
               "Move camera here")) {
        CameraFocus(BuildingCenter(b));
    }
}

/* ------------------------------------------------------------------ */
/* Windows                                                              */
/* ------------------------------------------------------------------ */
static Rectangle WindowFrame(const char* title, float w, float h) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    Rectangle r = {W / 2.0f - w / 2, H / 2.0f - h / 2 - 20, w, h};
    Panel(r);

    /* ribbon title from the pixel pack */
    Texture2D l = TexGet("ui/pixel/Thick outline/tile_0083.png"),
              m = TexGet("ui/pixel/Thick outline/tile_0084.png"),
              rr = TexGet("ui/pixel/Thick outline/tile_0085.png");
    float tw = MeasureTextEx(UiFont(), title, 22, 1).x + 60;
    float rx = r.x + r.width / 2 - tw / 2, ry = r.y - 18;
    DrawTexturePro(l, (Rectangle){0, 0, 16, 16}, (Rectangle){rx, ry, 32, 32}, (Vector2){0}, 0,
                   WHITE);
    DrawTexturePro(m, (Rectangle){0, 0, 16, 16}, (Rectangle){rx + 32, ry, tw - 64, 32},
                   (Vector2){0}, 0, WHITE);
    DrawTexturePro(rr, (Rectangle){0, 0, 16, 16}, (Rectangle){rx + tw - 32, ry, 32, 32},
                   (Vector2){0}, 0, WHITE);
    TextBold(title, rx + 30, ry + 4, 22, WHITE);

    if (IconButton((Rectangle){r.x + r.width - 50, r.y + 12, 36, 36}, Icon("cross"), false,
                   "Close")) {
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
    Rectangle r = WindowFrame("Town Hall Report", 780, 560);
    float x = r.x + 24, y = r.y + 30;
    Economy* e = &G.eco;
    Graph((Rectangle){x, y, 236, 120}, e->history, e->historyCount, COL_GOLD, "Treasury", true);
    Graph((Rectangle){x + 248, y, 236, 120}, e->popHistory, e->historyCount, SKYBLUE, "Population",
          false);
    Graph((Rectangle){x + 496, y, 236, 120}, e->happyHistory, e->historyCount, LIME, "Happiness",
          false);
    y += 136;
    Text(TextFormat("Yesterday: +%s income   -%s expenses", FmtMoney(e->incomeYesterday),
                    FmtMoney(e->expensesYesterday)),
         x, y, 17, COL_TEXT);
    y += 24;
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

    Text(TextFormat("Jobs %d/%d filled   Unemployed %d   Housing %d/%d", filled, jobs, unemployed,
                    e->population, e->housingTotal),
         x, y, 17, COL_TEXT);
    y += 24;
    Text(TextFormat("Arrivals %d   Departures %d   Births %d   Deaths %d", e->arrivals,
                    e->departures, e->births, e->deaths),
         x, y, 17, COL_DIM);
    y += 44;

    float tax = e->taxRate * 100;
    Slider((Rectangle){x, y, 330, 20}, &tax, 0, 30, "Tax rate", TextFormat("%d%%", (int)tax));
    e->taxRate = roundf(tax) / 100.0f;
    float price = e->priceLevel;
    Slider((Rectangle){x + 380, y, 330, 20}, &price, 0.5f, 2.0f, "Ticket prices",
           TextFormat("x%.2f", price));
    e->priceLevel = roundf(price * 20) / 20.0f;
    y += 40;
    Text("Higher taxes and prices = more money, but grumpier citizens.", x, y, 14, COL_DIM);
    y += 30;

    /* medals & rank */
    TextBold("Medals", x, y, 18, COL_GOLD);
    Texture2D rk = RankTex(TownRank());
    DrawTextureEx(rk, (Vector2){x + 120, y - 12}, 0, 0.6f, WHITE);
    Text(TextFormat("Rank: %s", RankName(TownRank())), x + 166, y + 2, 17, COL_GOLD);
    y += 34;

    for (int i = 0; i < 9; i++) {
        bool got = e->medals & (1 << i);
        Texture2D m =
            TexGet(TextFormat("ui/medals/%s_medal%d.png", got ? "shaded" : "flat", i + 1));
        Rectangle mr = {x + i * 80, y, 70, 96};
        DrawTextureEx(m, (Vector2){mr.x + 14, mr.y}, 0, 1.0f, got ? WHITE : Fade(BLACK, 0.45f));

        if (Hover(mr)) {
            snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s%s\n%s", MedalName(i),
                     got ? " (earned!)" : "", MedalDesc(i));
            G.ui.tooltipTimer = 0.1f;
        }
    }
}

static void CitizensWindow(void) {
    Rectangle r = WindowFrame("Citizens", 620, 520);
    float x = r.x + 24, y = r.y + 34;
    Rectangle list = {x, y, r.width - 48, r.height - 60};

    if (Hover(list)) {
        s_citizenScroll -= GetMouseWheelMove() * 3;
    }

    int idx[MAX_CITIZENS], n = 0;

    for (int i = 0; i < MAX_CITIZENS; i++) {
        if (G.citizens[i].alive && G.citizens[i].npc == 0) {
            idx[n++] = i;
        }
    }
    /* sort by happiness ascending so problems show first */
    for (int i = 0; i < n; i++) {
        for (int k = i + 1; k < n; k++) {
            if (G.citizens[idx[k]].happiness < G.citizens[idx[i]].happiness) {
                int t = idx[i];
                idx[i] = idx[k];
                idx[k] = t;
            }
        }
    }

    int rows = (int)(list.height / 26);
    s_citizenScroll = Clamp(s_citizenScroll, 0, (float)(n > rows ? n - rows : 0));
    int start = (int)s_citizenScroll;
    Text("Unhappiest first. Click to inspect.", x, y - 26, 14, COL_DIM);

    for (int k = start; k < n && k < start + rows; k++) {
        Citizen* c = &G.citizens[idx[k]];
        Rectangle rr = {x, y, list.width, 24};

        if (Hover(rr)) {
            DrawRectangleRec(rr, Fade(WHITE, 0.08f));
        }

        DrawTextureEx(FlagTex(c->flag), (Vector2){x + 2, y + 2}, 0, 0.3f, WHITE);
        DrawTextureEx(EmoteTex(MoodEmote(c->happiness)), (Vector2){x + 26, y}, 0, 0.6f, WHITE);
        Text(c->name, x + 50, y + 3, 16, COL_TEXT);
        Text(TextFormat("%d", (int)c->age), x + 210, y + 3, 16, COL_DIM);
        Text(ActivityName(c->act), x + 250, y + 3, 16, COL_DIM);
        Text(TextFormat("%d%%", (int)c->happiness), x + 430, y + 3, 16,
             c->happiness > 50 ? COL_GOOD : COL_BAD);
        Text(FmtMoney(c->money), x + 490, y + 3, 16, COL_GOLD);

        if (Clicked(rr)) {
            G.ui.selectedCitizen = idx[k];
            G.ui.selectedBuilding = -1;

            if (c->state != CS_HOME && c->state != CS_INSIDE) {
                CameraFocus(c->pos);
            } else if (c->target >= 0) {
                CameraFocus(BuildingCenter(&G.buildings[c->target]));
            }

            s_window = W_NONE;
        }

        y += 26;
    }

    if (n == 0) {
        Text("Nobody lives here yet. Build some houses!", x, y, 18, COL_DIM);
    }
}

static void LogWindow(void) {
    Rectangle r = WindowFrame("Town Chronicle", 640, 480);
    float x = r.x + 24, y = r.y + 34;
    int rows = (int)((r.height - 60) / 22);

    for (int i = G.logCount - 1, k = 0; i >= 0 && k < rows; i--, k++) {
        Text(G.log[i], x, y, 16, k == 0 ? COL_TEXT : COL_DIM);
        y += 22;
    }

    if (G.logCount == 0) {
        Text("Nothing has happened yet.", x, y, 16, COL_DIM);
    }
}

static void KeyRow(float x, float y, const char* key, const char* what) {
    Texture2D t = TexGet(TextFormat("ui/prompts/%s.png", key));

    if (t.id) {
        DrawTextureEx(t, (Vector2){x, y - 6}, 0, 0.5f, WHITE);
    } else {
        Text(key, x, y, 16, COL_GOLD);
    }

    Text(what, x + 40, y, 16, COL_TEXT);
}

static void HelpWindow(void) {
    Rectangle r = WindowFrame("How to play", 760, 540);
    float x = r.x + 30, y = r.y + 40;
    TextWrap(
        "Build homes and roads, then give your citizens food, fun, shops and "
        "nature. "
        "Every citizen has needs, two personality traits, friends and feelings. "
        "Happy towns attract newcomers and tourists; "
        "miserable citizens move away. Unlock bigger attractions as you grow!",
        (Rectangle){x, y, r.width - 60, 80}, 16, COL_DIM);
    y += 86;
    float c2 = x + 360;
    KeyRow(x, y, "keyboard_w", "W A S D / arrows: pan camera");
    KeyRow(c2, y, "keyboard_q", "Q / E: rotate camera");
    y += 34;
    KeyRow(x, y, "mouse_scroll", "Wheel: zoom");
    KeyRow(c2, y, "mouse_right", "Right-drag: pan  /  cancel tool");
    y += 34;
    KeyRow(x, y, "mouse_left", "Click: select / build / drag roads");
    KeyRow(c2, y, "keyboard_r", "R: rotate building");
    y += 34;
    KeyRow(x, y, "keyboard_space", "Space: pause");
    KeyRow(c2, y, "keyboard_1", "1 2 3: game speed");
    y += 34;
    KeyRow(x, y, "keyboard_b", "B: bulldoze tool");
    KeyRow(c2, y, "keyboard_o", "O: data overlays");
    y += 34;
    KeyRow(x, y, "keyboard_tab", "Tab: stats & medals");
    KeyRow(c2, y, "keyboard_c", "C: citizens list");
    y += 34;
    KeyRow(x, y, "keyboard_f5", "F5 / F9: quick save / load");
    KeyRow(c2, y, "keyboard_f2", "F2: toggle shadows");
    y += 34;
    KeyRow(x, y, "keyboard_h", "H: jump to town hall");
    KeyRow(c2, y, "keyboard_escape", "Esc: menu / cancel");
    y += 44;
    TextWrap(
        "Tips: buildings need a road or path touching their entrance (yellow "
        "arrow). Factories pollute - keep them away "
        "from homes. Trash bins stop litter near food stalls. Fire stations, "
        "clinics and police make people feel safe. "
        "The Catalog tab lets you place ANY model from every asset pack as "
        "decoration.",
        (Rectangle){x, y, r.width - 60, 120}, 15, COL_DIM);
}

static void MenuWindow(void) {
    Rectangle r = WindowFrame("Menu", 380, 524);
    float x = r.x + 40, y = r.y + 40, w = r.width - 80;

    if (Button((Rectangle){x, y, w, 44}, "Resume", Icon("forward"), false, NULL)) {
        s_window = W_NONE;
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, "Save game", Icon("save"), false, "Quick save (F5)")) {
        if (SaveGame("tinytopia.sav")) {
            Notify("Game saved.", EMO_STAR, LIME, -1, -1);
        }

        s_window = W_NONE;
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, "Load game", Icon("import"), false, "Quick load (F9)")) {
        if (LoadGame("tinytopia.sav")) {
            Notify("Game loaded.", EMO_STAR, LIME, -1, -1);
        } else {
            Notify("No save found.", EMO_QUESTION, ORANGE, -1, -1);
        }

        s_window = W_NONE;
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, G.settings.shadows ? "Shadows: on" : "Shadows: off",
               Icon("contrast"), G.settings.shadows, "Toggle shadows (F2)")) {
        G.settings.shadows = !G.settings.shadows;
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, G.settings.postfx ? "Effects: high" : "Effects: low",
               Icon("star"), G.settings.postfx, "Bloom, filmic tonemapping, anti-aliasing (F3)")) {
        G.settings.postfx = !G.settings.postfx;
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, G.settings.sfxVol > 0 ? "Sound: on" : "Sound: off",
               Icon(G.settings.sfxVol > 0 ? "audioOn" : "audioOff"), G.settings.sfxVol > 0, NULL)) {
        G.settings.sfxVol = G.settings.sfxVol > 0 ? 0 : 0.7f;
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, "Title screen", Icon("home"), false, NULL)) {
        {
            s_window = W_NONE;
            G.screen = SCREEN_TITLE;
        }
    }

    y += 54;

    if (Button((Rectangle){x, y, w, 44}, "Quit", Icon("power"), false, NULL)) {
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

    if (IsKeyPressed(KEY_O)) {
        if (!G.ui.overlay) {
            G.ui.overlay = true;
            G.ui.overlayType = 0;
        } else if (++G.ui.overlayType > 4) {
            G.ui.overlay = false;
        }
    }

    if (IsKeyPressed(KEY_B)) {
        G.ui.tool = TOOL_BULLDOZE;
        G.ui.tab = CAT_ROADS;
    }

    if (IsKeyPressed(KEY_ESCAPE) && G.ui.tool == TOOL_SELECT) {
        if (G.ui.selectedBuilding >= 0 || G.ui.selectedCitizen >= 0) {
            G.ui.selectedBuilding = G.ui.selectedCitizen = -1;
        } else {
            s_window = s_window == W_MENU ? W_NONE : W_MENU;
        }
    }

    if (IsKeyPressed(KEY_H)) {
        for (int i = 0; i < G.buildingCount; i++) {
            if (G.buildings[i].alive && strcmp(DEFS[G.buildings[i].def].id, "townhall") == 0) {
                CameraFocus(BuildingCenter(&G.buildings[i]));
            }
        }
    }
}

void UiDraw(void) {
    s_overNext = false;
    s_clickConsumed = false;
    TopBar();
    Notes();
    Toolbar();
    Minimap();
    CameraPad();

    if (G.ui.selectedCitizen >= 0) {
        CitizenInspector();
    } else if (G.ui.selectedBuilding >= 0) {
        BuildingInspector();
    }

    if (s_window != W_NONE) {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, 0.35f));
        Claim((Rectangle){0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()});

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
        }
    }

    if (G.ui.tool == TOOL_BUILD && G.ui.hoverX >= 0 && !G.ui.hoverValid && BuildReason()[0] &&
        !s_overNext) {
        snprintf(G.ui.tooltip, sizeof G.ui.tooltip, "%s", BuildReason());
        G.ui.tooltipTimer = 0.05f;
    }

    if (G.eco.speed == 0) {
        const char* p = "PAUSED";
        float w = MeasureTextEx(UiFont(), p, 28, 1).x;
        TextBold(p, GetScreenWidth() / 2.0f - w / 2, 80, 28, COL_GOLD);
    }

    if (G.settings.showFps) {
        Text(TextFormat("%d fps", GetFPS()), GetScreenWidth() - 80.0f, 72, 16, COL_DIM);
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

    /* logo ribbon */
    const char* title = "TINYTOPIA";
    float fs = 72;
    float tw = MeasureTextEx(UiFont(), title, fs, 2).x;
    float rw = tw + 160, rx = W / 2.0f - rw / 2, ry = H * 0.14f;
    Texture2D l = TexGet("ui/pixel/Thick outline/tile_0083.png"),
              m = TexGet("ui/pixel/Thick outline/tile_0084.png"),
              r = TexGet("ui/pixel/Thick outline/tile_0085.png");
    DrawTexturePro(l, (Rectangle){0, 0, 16, 16}, (Rectangle){rx, ry, 96, 96}, (Vector2){0}, 0,
                   WHITE);
    DrawTexturePro(m, (Rectangle){0, 0, 16, 16}, (Rectangle){rx + 96, ry, rw - 192, 96},
                   (Vector2){0}, 0, WHITE);
    DrawTexturePro(r, (Rectangle){0, 0, 16, 16}, (Rectangle){rx + rw - 96, ry, 96, 96},
                   (Vector2){0}, 0, WHITE);
    float bob = sinf(s_titleT * 2) * 4;
    DrawTextEx(UiFont(), title, (Vector2){W / 2.0f - tw / 2 + 4, ry + 10 + 4 + bob}, fs, 2,
               Fade(BLACK, 0.5f));
    DrawTextEx(UiFont(), title, (Vector2){W / 2.0f - tw / 2, ry + 10 + bob}, fs, 2, WHITE);
    const char* sub = "a cosy town & theme park tycoon";
    Text(sub, W / 2.0f - TextW(sub, 22) / 2, ry + 110, 22, COL_GOLD);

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

    if (IsKeyPressed(KEY_BACKSPACE) && strlen(G.titleName) > 0) {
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
        PlaySfx(SFX_MEDAL);
    }

    if (Button((Rectangle){x + bw + 10, y, bw, 50}, "Demo", Icon("star"), false,
               "Start with a pre-built showcase town")) {
        GameNew(G.titleName[0] ? G.titleName : "Tinytopia", s_flagCodes[s_flagIndex], 1234);
        GameBuildDemo();
        PlaySfx(SFX_MEDAL);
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

    Texture2D enter = TexGet("ui/prompts-1bit/tile_0135.png");

    if (enter.id) {
        float a = 0.55f + 0.45f * sinf(s_titleT * 3);
        DrawTextureEx(enter, (Vector2){W / 2.0f - 90, card.y + card.height + 18}, 0, 2.0f,
                      Fade(WHITE, a));
        Text("press Enter for a new town", W / 2.0f - 52, card.y + card.height + 24, 16,
             Fade(COL_TEXT, a));
    }

    Text("Made with raylib + Kenney assets (CC0)", 12, H - 26.0f, 14, Fade(COL_DIM, 0.8f));
    Text(GAME_VERSION, W - 60.0f, H - 26.0f, 14, Fade(COL_DIM, 0.8f));
    Tooltip();
    G.ui.mouseOverUI = s_overNext;
    Cursor();
}
