// A starter theme: everything the app can show, drawn as plainly as possible. Copy this folder,
// change the names and make it yours (docs/creating-themes.md goes through it).
//
// Top screen: a status line, then the highlighted game over its own art. Bottom screen: a heading,
// rows below it, and the two button prompts in the corners.
//
// `make` in app/ builds it into app/themes/example.theme. It isn't part of the app or the store.
#include "theme.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "share.h"
#include "share_image.h"
#include "ui.h"
#include "update.h"

#include "theme_module.h"           // after every other header

// ---- Colours: change these first
#define BACK_RGB    { 24, 27, 38 }                  // (a macro too: THEME_EXAMPLE's fade needs it)
static const Color BACK = BACK_RGB;                 // the bottom screen
static const Color PANEL = { 42, 47, 64 };          // rows, prompts
static const Color PANEL_ON = { 62, 70, 98 };       // the selected row
static const Color TEXT = { 240, 242, 248 };
static const Color SOFT = { 160, 168, 190 };        // descriptions, labels, locked achievements
static const Color ACCENT = { 90, 200, 190 };       // the selection, progress
static const Color GOOD = { 120, 215, 120 };        // unlocked, owned
static const Color BAD = { 240, 105, 95 };          // something failed
static const Color TRACK = { 70, 77, 102 };         // an empty progress bar
static const Color BLACK = { 0, 0, 0 };
static const Color WHITE = { 255, 255, 255 };

// ---- Where things go (pixels)
enum
{
    MARGIN = 10,
    ROW_W = BOTTOM_WIDTH - 2 * MARGIN,

    // The bottom screen's rows. The app needs LIST_TOP, LIST_ROWS * ROW_PITCH and ROW_PITCH too
    // (THEME_EXAMPLE), for scrolling and taps: achievements, store items and settings all use them.
    LIST_TOP = 28, LIST_ROWS = 4, ROW_PITCH = 45, ROW_H = 42, ROW_ICON = 32,
    ROW_TEXT_X = MARGIN + 6 + ROW_ICON + 8,
    ROW_RIGHT = MARGIN + ROW_W - 8,

    // The button prompts in the bottom corners, and their tap areas.
    TAB_W = 112, TAB_Y = 212,

    // The top screen's highlighted game.
    ICON_X = 24, ICON_Y = 62, BIG_ICON = 96,
    TOP_TEXT_X = ICON_X + BIG_ICON + 20, TOP_TEXT_W = TOP_WIDTH - 36 - TOP_TEXT_X,

    // The Library: a search and a sort button, then a grid of icons.
    TOOL_Y = 5, TOOL_H = 19, SEARCH_W = 170, SORT_X = MARGIN + SEARCH_W + 6, SORT_W = BOTTOM_WIDTH - MARGIN - SORT_X,
    GRID_COLUMNS = 5, GRID_ROWS = 3, GRID_CELL = 60, GRID_X = (BOTTOM_WIDTH - GRID_COLUMNS * GRID_CELL) / 2, GRID_Y = 28,
    // Its sort and filter sheet: two columns of lines.
    SHEET_Y = 48, SHEET_PITCH = 30, SHEET_W = (BOTTOM_WIDTH - 3 * MARGIN) / 2,

    // How far in front of (or, below 0, behind) the screen, with the 3D slider up.
    DEPTH_ART = -8, DEPTH_ICON = 4, DEPTH_POPUP = 8,
};

extern const Theme THEME_EXAMPLE;

// ---- Pieces

static void Centred(gfxScreen_t screen, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, (Draw_Width(screen) - Draw_TextWidth(text, scale)) / 2, y, scale, color, text, 0);
}

// Text ending at right. Returns where it starts.
static int RightText(gfxScreen_t screen, int right, int y, Color color, const char *text)
{
    int x = right - Draw_TextWidth(text, 1);
    Draw_Text(screen, x, y, 1, color, text, 0);
    return x;
}

// A label, "done / total" at its right, and a bar below. Returns the y below it.
static int DrawStat(gfxScreen_t screen, int x, int y, int w, const char *label, int done, int total)
{
    char text[32];
    int  filled = total > 0 ? w * done / total : 0;
    snprintf(text, sizeof(text), "%d / %d", done, total);
    Draw_Text(screen, x, y, 1, SOFT, label, 0);
    RightText(screen, x + w, y, TEXT, text);
    Draw_RoundRect(screen, x, y + 16, w, 6, 3, TRACK);
    if (filled >= 6)
        Draw_RoundRect(screen, x, y + 16, filled, 6, 3, ACCENT);
    return y + 30;
}

static void DrawRow(int y, bool selected)
{
    Draw_RoundRect(GFX_BOTTOM, MARGIN, y, ROW_W, ROW_H, 8, selected ? PANEL_ON : PANEL);
    if (selected)
        Draw_RoundRing(GFX_BOTTOM, MARGIN, y, ROW_W, ROW_H, 8, 2, ACCENT, 16);
}

// A row's name (cut before right) and one line of description.
static void DrawRowText(int y, int right, Color color, const char *name, const char *description)
{
    char line[128];
    Ui_Ellipsize(line, sizeof(line), name, right - 6 - ROW_TEXT_X);
    Draw_Text(GFX_BOTTOM, ROW_TEXT_X, y + 6, 1, color, line, 0);
    Ui_Ellipsize(line, sizeof(line), description, ROW_RIGHT - ROW_TEXT_X);
    Draw_Text(GFX_BOTTOM, ROW_TEXT_X, y + 23, 1, SOFT, line, 0);
}

// What the buttons do now, as the app says (g_tabs), in the bottom corners.
static void DrawPrompts(void)
{
    for (int side = TAB_LEFT; side <= TAB_RIGHT; side++)
    {
        const UiTab *tab = &g_tabs[side];
        char text[48];
        if (tab->key == 0)
            continue;
        int x = side == TAB_LEFT ? 4 : BOTTOM_WIDTH - TAB_W + 4, w = TAB_W - 8;
        snprintf(text, sizeof(text), "%s: %s", tab->button, tab->label);
        Draw_RoundRect(GFX_BOTTOM, x, TAB_Y + 3, w, 21, 8, g_tabPressed == side ? PANEL_ON : PANEL);
        Draw_Text(GFX_BOTTOM, x + (w - Draw_TextWidth(text, 1)) / 2, TAB_Y + 7, 1, ACCENT, text, 0);
    }
}

// ---- Top screen

static int s_minute = -1;           // the minute the clock shows

// What every page of the top screen starts with: a background where there's no art, then the
// tracker, the three sections and the clock along the top, and the settings and version below.
static void StartTop(int heroLevel)
{
    time_t now = time(NULL);
    char   text[32];

    Draw_Depth(0);
    if (heroLevel == 0)
        Draw_Rect(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, BLACK);

    Draw_RoundRect(GFX_TOP, MARGIN, 8, 8, 8, 4, g_trackerRunning ? GOOD : BAD);
    Draw_TextShadow(GFX_TOP, MARGIN + 13, 5, 1, SOFT, g_trackerRunning ? "Tracker on" : "Tracker off", 0);

    int x = 116;
    x += Draw_TextShadow(GFX_TOP, x, 5, 1, SOFT, "L", 0) + 12;
    for (int i = 0; i < SECTION_COUNT; i++)
        x += Draw_TextShadow(GFX_TOP, x, 5, 1, i == g_section ? ACCENT : SOFT, Ui_SectionName(i), 0) + 12;
    Draw_TextShadow(GFX_TOP, x, 5, 1, SOFT, "R", 0);

    strftime(text, sizeof(text), "%H:%M", gmtime(&now));        // (the 3DS's clock is already local)
    Draw_TextShadow(GFX_TOP, TOP_WIDTH - MARGIN - Draw_TextWidth(text, 1), 5, 1, SOFT, text, 0);
    s_minute = (int)(now / 60);

    Draw_TextShadow(GFX_TOP, MARGIN, 222, 1, SOFT, "X: Settings", 0);
    snprintf(text, sizeof(text), "Ver. %s", Update_AppVersion());
    Draw_TextShadow(GFX_TOP, TOP_WIDTH - MARGIN - Draw_TextWidth(text, 1), 222, 1, SOFT, text, 0);
}

// True when the clock has moved on: the app then draws the top screen again.
static bool TopChanged(void)
{
    return (int)(time(NULL) / 60) != s_minute;
}

static bool TopCovers(int heroLevel)
{
    (void)heroLevel;
    return true;                    // StartTop and DrawTopBackground set every pixel between them
}

// The game's art, into both eyes' images at once.
static void DrawTopBackground(int heroLevel)
{
    if (heroLevel > 0)
        Draw_Hero(g_heroDim, heroLevel, DEPTH_ART);
}

static void DrawBigIcon(const u16 *icon)
{
    Draw_Depth(DEPTH_ICON);
    if (icon != NULL)
        Draw_IconScaled(GFX_TOP, ICON_X, ICON_Y, BIG_ICON, 14, icon, 0, NULL, 0);
    else
        Draw_RoundRect(GFX_TOP, ICON_X, ICON_Y, BIG_ICON, BIG_ICON, 14, PANEL);
    Draw_Depth(0);
}

static void DrawGameTop(int game)
{
    const Game *g = &g_games[game];
    char when[32], text[64];

    DrawBigIcon(g->hasIcon ? g->icon : NULL);
    int y = Ui_DrawWrappedScaled(GFX_TOP, TOP_TEXT_X, 42, TOP_TEXT_W, 2 * LINE_H, 2, TEXT, g->title, 2) + 8;
    y = DrawStat(GFX_TOP, TOP_TEXT_X, y, TOP_TEXT_W, "Achievements", g->unlocked, g->total);
    y = DrawStat(GFX_TOP, TOP_TEXT_X, y, TOP_TEXT_W, "Points", g->earned, g->points);
    Ui_LastPlayed(game, when, sizeof(when));
    snprintf(text, sizeof(text), "Last played: %s", when);
    Draw_Text(GFX_TOP, TOP_TEXT_X, y, 1, SOFT, text, 0);
    Ui_PlayTime(game, when, sizeof(when));
    if (when[0] != '\0')            // ("": not known)
    {
        snprintf(text, sizeof(text), "Play time: %s", when);
        Draw_Text(GFX_TOP, TOP_TEXT_X, y + 16, 1, SOFT, text, 0);
    }
}

static void DrawTotals(gfxScreen_t screen, int x, int y, int w)
{
    UiTotals t;
    Ui_Totals(&t);
    y = DrawStat(screen, x, y, w, "Achievements", t.unlocked, t.total);
    y = DrawStat(screen, x, y, w, "Points", t.earned, t.points);
    DrawStat(screen, x, y, w, "Games complete", t.complete, g_gameCount);
}

// Home: position selected in the row (the games played last, then the one for all of them).
static void DrawTop(int selected, int heroLevel)
{
    char text[32];

    StartTop(heroLevel);
    if (g_gameCount == 0)
    {
        Centred(GFX_TOP, 100, 1, TEXT, "No games with achievements found.");
        return;
    }
    if (Ui_IsAll(selected))
    {
        snprintf(text, sizeof(text), "All %d games", g_gameCount);
        Centred(GFX_TOP, 46, 2, TEXT, text);
        DrawTotals(GFX_TOP, 90, 88, TOP_WIDTH - 180);
    }
    else if (selected < g_gameCount)
        DrawGameTop(selected);

    // Left and Right go on from here.
    if (selected > 0)
        Draw_TextShadow(GFX_TOP, 6, 100, 2, ACCENT, "<", 0);
    if (selected < Ui_RowPositions() - 1)
        Draw_TextShadow(GFX_TOP, TOP_WIDTH - 6 - Draw_TextWidth(">", 2), 100, 2, ACCENT, ">", 0);
}

// The Library: game is an index in g_games, -1 when nothing matches the search.
static void DrawLibraryTop(int game, int heroLevel)
{
    StartTop(heroLevel);
    if (game >= 0)
        DrawGameTop(game);
    else
        Centred(GFX_TOP, 100, 1, SOFT, "No game to show.");
}

// What an item of the store costs, or why it can't be bought.
static const char *Price(int i, Color *color, char *out, size_t size)
{
    const StoreItem *item = Store_Item(i);
    *color = SOFT;
    if (Store_Owned(i))
    {
        *color = GOOD;
        return "Owned";
    }
    if (Store_Needs(i) != NULL)
        return "Locked";
    if (item->price == 0)
        return "Free";
    if (g_coins >= item->price)
        *color = ACCENT;
    snprintf(out, size, "%d coins", item->price);
    return out;
}

static void DrawStoreTop(int heroLevel)
{
    char  text[32];
    Color color;

    StartTop(heroLevel);
    if (g_count == 0)
    {
        Centred(GFX_TOP, 100, 1, SOFT, "Nothing for sale yet.");
        return;
    }
    const StoreItem *item = Store_Item(g_selected);
    int x = 226, w = TOP_WIDTH - MARGIN - x;
    if (!Ui_DrawStorePreview(GFX_TOP, g_selected, 14, 60, 200, 120))    // a picture of a theme
    {
        DrawBigIcon(Ui_StoreIcon(g_selected));
        x = TOP_TEXT_X, w = TOP_TEXT_W;
    }
    int y = Ui_DrawWrappedScaled(GFX_TOP, x, 56, w, 2 * LINE_H, 2, TEXT, item->name, 2) + 4;
    const char *price = Price(g_selected, &color, text, sizeof(text));
    Draw_Text(GFX_TOP, x, y, 1, color, price, 0);
    const char *needs = Store_Needs(g_selected);
    Ui_DrawWrapped(GFX_TOP, x, y + 20, w, LINE_H + 3, SOFT, needs != NULL ? needs : item->description, 5);
}

// ---- Bottom screen

static void StartBottom(const char *heading, const char *right)
{
    Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, BACK);
    int end = BOTTOM_WIDTH - MARGIN;
    if (right != NULL)
        end = RightText(GFX_BOTTOM, end, 7, ACCENT, right) - 8;
    char line[96];
    Ui_Ellipsize(line, sizeof(line), heading, end - MARGIN);
    Draw_Text(GFX_BOTTOM, MARGIN, 7, 1, TEXT, line, 0);
}

static void DrawAchievement(int i, int y)
{
    char text[32];
    bool unlocked = g_unlocked[i];

    DrawRow(y, i == g_selected);
    Draw_TrophyScaled(GFX_BOTTOM, MARGIN + 6, y + (ROW_H - ROW_ICON) / 2, ROW_ICON, Ui_AchievementIcon(i, unlocked));
    snprintf(text, sizeof(text), "%d pts", g_points[i]);
    int right = RightText(GFX_BOTTOM, ROW_RIGHT, y + 6, unlocked ? ACCENT : SOFT, text);
    if (!unlocked)
    {
        // How far it is, or that it can be missed for good.
        if (g_partsTotal[i] > 0)
        {
            snprintf(text, sizeof(text), "%d/%d", g_partsDone[i], g_partsTotal[i]);
            right = RightText(GFX_BOTTOM, right - 8, y + 6, ACCENT, text);
        }
        else if (Ui_Measured(i, false, text, sizeof(text)))
            right = RightText(GFX_BOTTOM, right - 8, y + 6, ACCENT, text);
        if (g_missable[i])
            right = RightText(GFX_BOTTOM, right - 8, y + 6, BAD, "Missable");
    }
    DrawRowText(y, right, unlocked ? GOOD : TEXT, g_names[i], g_descriptions[i]);
}

static void DrawStoreItem(int i, int y)
{
    char  text[32];
    Color color;
    const StoreItem *item = Store_Item(i);

    DrawRow(y, i == g_selected);
    Draw_TrophyScaled(GFX_BOTTOM, MARGIN + 6, y + (ROW_H - ROW_ICON) / 2, ROW_ICON, Ui_StoreIcon(i));
    const char *price = Price(i, &color, text, sizeof(text));
    int right = RightText(GFX_BOTTOM, ROW_RIGHT, y + 6, color, price);
    DrawRowText(y, right, TEXT, item->name, item->description);
}

// The rows showing with the list scrolled by scroll pixels, cut at its edges.
static void DrawRows(int scroll, void (*draw)(int i, int y))
{
    Draw_ClipRows(LIST_TOP, LIST_TOP + LIST_ROWS * ROW_PITCH);
    for (int i = scroll / ROW_PITCH; i < g_count; i++)
    {
        int y = LIST_TOP + i * ROW_PITCH - scroll;
        if (y >= LIST_TOP + LIST_ROWS * ROW_PITCH)
            break;
        draw(i, y);
    }
    Draw_ClipRows(0, SCREEN_HEIGHT);
}

// The achievement in full.
static void DrawDetails(int i)
{
    char text[48];
    bool unlocked = g_unlocked[i];
    const int x = MARGIN + 4, w = BOTTOM_WIDTH - 2 * x;

    snprintf(text, sizeof(text), "%d of %d", i + 1, g_count);
    StartBottom(unlocked ? "Unlocked" : "Locked", text);
    Draw_TrophyIcon(GFX_BOTTOM, x, 32, Ui_AchievementIcon(i, unlocked));
    snprintf(text, sizeof(text), "%d points%s", g_points[i], g_missable[i] ? ", missable" : "");
    Draw_Text(GFX_BOTTOM, x + ICON_SIZE + 10, 36, 1, ACCENT, text, 0);
    int y = Ui_DrawWrapped(GFX_BOTTOM, x + ICON_SIZE + 10, 54, w - ICON_SIZE - 10, LINE_H + 3, unlocked ? GOOD : TEXT, g_names[i], 2);
    if (y < 90)
        y = 90;
    y = Ui_DrawWrapped(GFX_BOTTOM, x, y, w, LINE_H + 3, SOFT, g_descriptions[i], g_partsTotal[i] > 0 ? 3 : 6) + 6;

    // Its parts in two columns ("@parts"), or how far its number has got.
    if (g_partsTotal[i] > 0)
        for (int k = 0; k < g_partsTotal[i] && y + (k / 2) * 16 < TAB_Y - LINE_H; k++)
        {
            int part = g_partFirst[i] + k;
            Ui_Ellipsize(text, sizeof(text), g_partNames[part], w / 2 - 8);
            Draw_Text(GFX_BOTTOM, x + (k % 2) * (w / 2), y + (k / 2) * 16, 1, g_partDone[part] ? GOOD : SOFT, text, 0);
        }
    else if (Ui_Measured(i, true, text, sizeof(text)))
        Draw_Text(GFX_BOTTOM, x, y, 1, ACCENT, text, 0);
}

// While a game is being chosen: its latest unlocks, then every game added up.
static void DrawStats(int game, bool loaded)
{
    StartBottom(g_games[game].title, NULL);
    Draw_Text(GFX_BOTTOM, MARGIN, 30, 1, SOFT, "Recently unlocked", 0);
    if (!loaded || g_recentCount == 0)
        Draw_Text(GFX_BOTTOM, MARGIN, 50, 1, TEXT, loaded ? "None yet." : "Loading...", 0);
    else
        for (int k = 0; k < g_recentCount; k++)
        {
            char line[96];
            int  i = g_recent[k], y = 48 + k * 26;
            Draw_TrophyScaled(GFX_BOTTOM, MARGIN, y, 22, Ui_AchievementIcon(i, true));
            Ui_Ellipsize(line, sizeof(line), g_names[i], ROW_W - 30);
            Draw_Text(GFX_BOTTOM, MARGIN + 30, y + 4, 1, GOOD, line, 0);
        }
    UiTotals t;
    Ui_Totals(&t);
    Draw_Text(GFX_BOTTOM, MARGIN, 142, 1, SOFT, "All games", 0);
    DrawStat(GFX_BOTTOM, MARGIN, 162, ROW_W, "Achievements", t.unlocked, t.total);
}

static void DrawBottom(int game, int scroll, bool details, bool loaded)
{
    char text[48];

    if (g_gameCount == 0)
    {
        StartBottom("3DS Achievements", NULL);
        Centred(GFX_BOTTOM, 100, 1, SOFT, "Games go in /achievements/games on the SD card.");
    }
    else if (Ui_IsStore(game))
    {
        if (g_coins >= 0)
            snprintf(text, sizeof(text), "%d Play Coins", g_coins);
        else
            snprintf(text, sizeof(text), "Couldn't read your Play Coins");
        StartBottom("Store", text);
        DrawRows(scroll, DrawStoreItem);
    }
    else if (Ui_IsAll(game))
    {
        StartBottom("Every game", NULL);
        Centred(GFX_BOTTOM, 90, 1, TEXT, "A opens the Library:");
        Centred(GFX_BOTTOM, 108, 1, SOFT, "all your games, to sort, filter and search.");
    }
    else if (game >= g_gameCount)
        StartBottom("", NULL);      // (an empty position: only with Theme.minPositions above 1)
    else if (g_picking)
        DrawStats(game, loaded);
    else if (details)
        DrawDetails(g_selected);
    else
    {
        snprintf(text, sizeof(text), "%d/%d", g_games[game].unlocked, g_games[game].total);
        StartBottom(g_games[game].title, text);
        if (loaded && g_count > 0)
            DrawRows(scroll, DrawAchievement);
        else
            Centred(GFX_BOTTOM, 100, 1, SOFT, loaded ? "No achievements for this game." : "Loading...");
    }
    DrawPrompts();
}

// ---- The Library

static void DrawSheet(void)
{
    StartBottom("Sort and filter", NULL);
    for (int column = 0; column < 2; column++)
    {
        int x = MARGIN + column * (SHEET_W + MARGIN);
        Draw_Text(GFX_BOTTOM, x + 2, SHEET_Y - 18, 1, SOFT, column == 0 ? "Sort by" : "Show", 0);
        for (int k = 0; k < (column == 0 ? SORT_COUNT : SHOW_COUNT); k++)
        {
            int  y = SHEET_Y + k * SHEET_PITCH;
            bool chosen = k == (column == 0 ? g_librarySort : g_libraryShow);
            Draw_RoundRect(GFX_BOTTOM, x, y, SHEET_W, SHEET_PITCH - 4, 7, PANEL);
            if (g_sortCursor == (column == 0 ? k : SORT_COUNT + k))
                Draw_RoundRing(GFX_BOTTOM, x, y, SHEET_W, SHEET_PITCH - 4, 7, 2, ACCENT, 16);
            Draw_Text(GFX_BOTTOM, x + 10, y + 6, 1, chosen ? ACCENT : TEXT, column == 0 ? Ui_SortName(k) : Ui_ShowName(k), 0);
        }
    }
}

static void DrawLibraryBottom(void)
{
    char text[48];

    if (g_sortOpen)
    {
        DrawSheet();
        DrawPrompts();
        return;
    }
    Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, BACK);
    Draw_RoundRect(GFX_BOTTOM, MARGIN, TOOL_Y, SEARCH_W, TOOL_H, 6, PANEL);
    Draw_RoundRect(GFX_BOTTOM, SORT_X, TOOL_Y, SORT_W, TOOL_H, 6, PANEL);
    Ui_Ellipsize(text, sizeof(text), g_libraryQuery[0] != '\0' ? g_libraryQuery : "Y: Search", SEARCH_W - 16);
    Draw_Text(GFX_BOTTOM, MARGIN + 8, TOOL_Y + 3, 1, g_libraryQuery[0] != '\0' ? TEXT : SOFT, text, 0);
    Ui_Ellipsize(text, sizeof(text), Ui_SortName(g_librarySort), SORT_W - 16);
    Draw_Text(GFX_BOTTOM, SORT_X + 8, TOOL_Y + 3, 1, SOFT, text, 0);

    if (g_libraryCount == 0)
        Centred(GFX_BOTTOM, 100, 1, SOFT, "No games match.");
    for (int k = 0; k < GRID_COLUMNS * GRID_ROWS; k++)
    {
        int i = g_libraryTop * GRID_COLUMNS + k;
        if (i >= g_libraryCount)
            break;
        const Game *g = &g_games[g_library[i]];
        int x = GRID_X + (k % GRID_COLUMNS) * GRID_CELL, y = GRID_Y + (k / GRID_COLUMNS) * GRID_CELL;
        if (i == g_librarySelected)
            Draw_RoundRect(GFX_BOTTOM, x + 2, y, GRID_CELL - 4, GRID_CELL - 1, 9, ACCENT);
        if (g->hasIcon)
            Draw_IconScaled(GFX_BOTTOM, x + 6, y + 3, ICON_SIZE, 6, g->icon, 0, NULL, 0);
        else
            Draw_RoundRect(GFX_BOTTOM, x + 6, y + 3, ICON_SIZE, ICON_SIZE, 6, PANEL);
        Draw_Rect(GFX_BOTTOM, x + 6, y + 53, ICON_SIZE, 3, TRACK);
        if (g->total > 0)
            Draw_Rect(GFX_BOTTOM, x + 6, y + 53, ICON_SIZE * g->unlocked / g->total, 3, GOOD);
    }
    DrawPrompts();
}

// What's under the stylus at x, y in the Library.
static int LibraryAt(int x, int y)
{
    if (g_sortOpen)
    {
        int column = x < MARGIN + SHEET_W + MARGIN / 2 ? 0 : 1, k = (y - SHEET_Y) / SHEET_PITCH;
        if (y < SHEET_Y || k >= (column == 0 ? SORT_COUNT : SHOW_COUNT))
            return LIBRARY_TAP_NONE;
        return column == 0 ? k : SORT_COUNT + k;
    }
    if (y < GRID_Y)
        return x < SORT_X ? LIBRARY_TAP_SEARCH : LIBRARY_TAP_SORT;
    if (x < GRID_X || x >= GRID_X + GRID_COLUMNS * GRID_CELL || y >= GRID_Y + GRID_ROWS * GRID_CELL)
        return LIBRARY_TAP_NONE;
    int i = (g_libraryTop + (y - GRID_Y) / GRID_CELL) * GRID_COLUMNS + (x - GRID_X) / GRID_CELL;
    return i < g_libraryCount ? i : LIBRARY_TAP_NONE;
}

static const ThemeSections SECTIONS =
{
    .libraryColumns = GRID_COLUMNS,
    .libraryRows = GRID_ROWS,
    .drawLibraryTop = DrawLibraryTop,
    .drawStoreTop = DrawStoreTop,
    .drawLibraryBottom = DrawLibraryBottom,
    .libraryAt = LibraryAt,
};

// ---- Settings, popups, sharing

static void DrawSettingsTop(int item)
{
    UiSetting s;
    Ui_Setting(item, &s);
    StartTop(0);
    int x = 40, w = TOP_WIDTH - 80;
    if (g_menu == MENU_THEMES && Ui_DrawThemePreview(GFX_TOP, item, 14, 60, 200, 120))
        x = 226, w = TOP_WIDTH - MARGIN - x;
    int y = Ui_DrawWrappedScaled(GFX_TOP, x, 56, w, 2 * LINE_H, 2, TEXT, s.name, 2) + 4;
    Draw_Text(GFX_TOP, x, y, 1, s.on ? ACCENT : SOFT, s.value, 0);
    Ui_DrawWrapped(GFX_TOP, x, y + 20, w, LINE_H + 3, SOFT, s.description, 6);
}

// The settings' lines, scrolled in pixels (g_menuScrollPixels, theme API 14) so a drag moves them with
// the stylus, clipped like the achievements.
static void DrawSettingsBottom(int item)
{
    const int scroll = g_menuScrollPixels;
    StartBottom(Ui_MenuTitle(), NULL);
    Draw_ClipRows(LIST_TOP, LIST_TOP + LIST_ROWS * ROW_PITCH);
    for (int i = scroll / ROW_PITCH; i < Ui_MenuCount(); i++)
    {
        UiSetting s;
        char line[64];
        int  y = LIST_TOP + i * ROW_PITCH - scroll;
        if (y >= LIST_TOP + LIST_ROWS * ROW_PITCH)
            break;
        Ui_Setting(i, &s);
        DrawRow(y, i == item);
        int right = RightText(GFX_BOTTOM, ROW_RIGHT, y + 14, s.on ? ACCENT : SOFT, s.value);
        Ui_Ellipsize(line, sizeof(line), s.name, right - 8 - (MARGIN + 10));
        Draw_Text(GFX_BOTTOM, MARGIN + 10, y + 14, 1, TEXT, line, 0);
    }
    Draw_ClipRows(0, SCREEN_HEIGHT);
    DrawPrompts();
}

// A message over the top screen (Ui_PopupText has its words). alone: on two cleared screens, while
// something downloads.
static void DrawPopup(bool alone)
{
    PopupText t;
    char      text[64];
    const int w = 376;

    (void)alone;
    Ui_PopupText(&t);
    int h = 52 + 16 * (t.lineCount + (t.showCode ? 1 : 0)) + (t.progress ? 16 : 0) + (t.buttonA != NULL ? 22 : 0);
    int x = (TOP_WIDTH - w) / 2, y = (SCREEN_HEIGHT - h) / 2;

    Draw_Depth(DEPTH_POPUP);
    Draw_RoundRect(GFX_TOP, x - 2, y - 2, w + 4, h + 4, 12, t.problem ? BAD : ACCENT);
    Draw_RoundRect(GFX_TOP, x, y, w, h, 10, BACK);
    Centred(GFX_TOP, y + 8, 2, TEXT, t.title);
    y += 42;
    if (t.showCode)
    {
        snprintf(text, sizeof(text), "Error 0x%08lX", (unsigned long)t.code);
        Centred(GFX_TOP, y, 1, BAD, text);
        y += 16;
    }
    for (int i = 0; i < t.lineCount; i++, y += 16)
        Centred(GFX_TOP, y, 1, i == 0 && t.emphasizeFirst ? TEXT : SOFT, t.lines[i]);
    if (t.progress)
    {
        int bar = w - 48, filled = t.total > 0 ? (int)((long long)bar * t.done / t.total) : 0;
        Draw_RoundRect(GFX_TOP, x + 24, y + 4, bar, 6, 3, TRACK);
        if (filled >= 6)
            Draw_RoundRect(GFX_TOP, x + 24, y + 4, filled, 6, 3, ACCENT);
        y += 16;
    }
    if (t.buttonA != NULL)
    {
        if (t.buttonB != NULL)
            snprintf(text, sizeof(text), "A: %s     B: %s", t.buttonA, t.buttonB);
        else
            snprintf(text, sizeof(text), "A: %s", t.buttonA);
        Centred(GFX_TOP, y + 6, 1, ACCENT, text);
    }
}

// The image of the game's progress, as it will be shared.
static void DrawShareTop(void)
{
    ShareView v;
    Share_View(&v);
    Draw_Image(GFX_TOP, (TOP_WIDTH - SHARE_PREVIEW) / 2, 0, SHARE_PREVIEW, SHARE_PREVIEW, v.preview);
}

static void DrawShareBottom(void)
{
    ShareView v;
    Share_View(&v);
    StartBottom("Share", NULL);
    switch (v.state)
    {
        case SHARE_OPENING:
        case SHARE_MAKING:
            Centred(GFX_BOTTOM, 100, 1, TEXT, "Making the image...");
            break;
        case SHARE_NO_MEMORY:
            Centred(GFX_BOTTOM, 100, 1, BAD, "There wasn't enough memory for the image.");
            break;
        case SHARE_NO_WIFI:
            Centred(GFX_BOTTOM, 92, 1, TEXT, "Connect the 3DS to Wi-Fi to send it to a phone,");
            Centred(GFX_BOTTOM, 108, 1, SOFT, "or press A to save it to the SD card.");
            break;
        case SHARE_SERVER_FAILED:
            Centred(GFX_BOTTOM, 92, 1, BAD, "Couldn't start sharing.");
            Centred(GFX_BOTTOM, 108, 1, SOFT, "Press A to save it to the SD card.");
            break;
        case SHARE_SERVING:
        {
            // The QR code, black on white, with the 4 empty modules around it that phones look for.
            int modules = v.qrSize + 8, size = 144 / modules, box = modules * size, x = (BOTTOM_WIDTH - box) / 2, y = 26;
            Draw_Rect(GFX_BOTTOM, x, y, box, box, WHITE);
            for (int row = 0; row < v.qrSize; row++)
                for (int column = 0; column < v.qrSize; column++)
                    if (Share_QrModule(column, row))
                        Draw_Rect(GFX_BOTTOM, x + (4 + column) * size, y + (4 + row) * size, size, size, BLACK);
            Centred(GFX_BOTTOM, y + box + 5, 1, TEXT, "Scan with a phone on the same Wi-Fi");
            break;
        }
    }
    Centred(GFX_BOTTOM, TAB_Y - 18, 1, v.tone == SHARE_GOOD ? GOOD : v.tone == SHARE_BAD ? BAD : SOFT, v.status);
    DrawPrompts();
}

// ---- The theme

static void DrawLoading(void)
{
    Centred(GFX_TOP, 106, 1, TEXT, "Loading...");
}

// The app calls this when it starts with this theme and when it's chosen: say here what else it does.
static void Reset(void)
{
    s_minute = -1;
    Theme_SetSections(&THEME_EXAMPLE, &SECTIONS);
}

// Nothing here moves by itself.
static bool Animate(int selected, int ms)
{
    (void)selected;
    (void)ms;
    return false;
}

const Theme THEME_EXAMPLE =
{
    .id = "example",
    .name = "Example",
    .description = "A plain starter theme, for making your own.",
    .font = DRAW_FONT_INTER,
    .listTop = LIST_TOP,
    .listHeight = LIST_ROWS * ROW_PITCH,
    .boxHeight = ROW_PITCH,
    .tabWidth = TAB_W,
    .tabTop = TAB_Y,
    .minPositions = 1,
    .gameList = true,
    .fadeTop = BACK_RGB,
    .fadeBottom = BACK_RGB,
    .drawLoading = DrawLoading,
    .reset = Reset,
    .animate = Animate,
    .topCovers = TopCovers,
    .drawTopBackground = DrawTopBackground,
    .drawTop = DrawTop,
    .drawPopup = DrawPopup,
    .drawBottom = DrawBottom,
    .topChanged = TopChanged,
    .drawShareTop = DrawShareTop,
    .drawShareBottom = DrawShareBottom,
    .drawSettingsTop = DrawSettingsTop,
    .drawSettingsBottom = DrawSettingsBottom,
};

THEME_MODULE_DEFINE(THEME_EXAMPLE, "example", "Example", "A plain starter theme, for making your own.")
