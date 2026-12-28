// The "DS" theme: in the spirit of the original Nintendo DS menu, drawn from scratch (nothing
// of the DS's own): graph paper, silver buttons, the chosen one edged in a favourite colour, an
// analog clock on the top screen. Choosing a game: the clock and the highlighted game's details on
// top, the games (and the store) as a grid of buttons below, two across.
//
// In the store (achievements/store/items.txt). To change it, give your copy an id of its own: the app
// puts a bought theme's own file back (docs/creating-themes.md).
#include "theme.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "share.h"
#include "share_image.h"
#include "ui.h"
#include "update.h"

// Sold from the store, also to released apps with theme API 2: kept at that version so they
// keep loading it (theme_module.h). So nothing newer by name: missable marks (API 3),
// achievements done in parts (API 4) and each achievement's own picture (API 5) are read
// through the ThemeApi only when the app has them (HasMissable, HasParts, HasIcons), taps
// on the games' buttons (API 7) work only in an app that has them (HasPickTaps), and so do
// the Home, Library and Store sections (API 11, HasSections).
#define THEME_MODULE_API    2
#include "theme_module.h"           // after every other header

// Missable marks ("@missable", theme API 3), achievements done in parts ("@parts", theme API 4)
// and each achievement's own picture (icons.bin, theme API 5): the app's ThemeApi has them from
// those versions.
#ifdef THEME_MODULE
static bool HasMissable(void)
{
    return theme_api->version >= 3 && theme_api->size >= THEME_API_SIZE_3;
}
static bool HasParts(void)
{
    return theme_api->version >= 4 && theme_api->size >= THEME_API_SIZE_4;
}
static bool HasIcons(void)
{
    return theme_api->version >= 5 && theme_api->size >= THEME_API_SIZE_5;
}
static bool HasPickTaps(void)
{
    return theme_api->version >= 7 && theme_api->size >= THEME_API_SIZE_7;
}
static bool HasOverlay(void)        // the look in games (theme API 8)
{
    return theme_api->version >= 8 && theme_api->size >= THEME_API_SIZE_8;
}
static bool HasSections(void)       // Home, Library and Store (theme API 11)
{
    return theme_api->version >= 11 && theme_api->size >= THEME_API_SIZE_11;
}
static bool HasPreviews(void)       // pictures of the themes (theme API 12)
{
    return theme_api->version >= 12 && theme_api->size >= THEME_API_SIZE_12;
}
static bool HasPlayTime(void)       // play time from the 3DS's play log (theme API 13)
{
    return theme_api->version >= 13 && theme_api->size >= THEME_API_SIZE_13;
}
static bool HasScrollPixels(void)   // the settings' scroll in pixels (theme API 14)
{
    return theme_api->version >= 14 && theme_api->size >= THEME_API_SIZE_14;
}
static bool HasPartsView(void)      // an achievement's parts scroll in its full view (theme API 15)
{
    return theme_api->version >= 15 && theme_api->size >= THEME_API_SIZE_15;
}
#define API_FIELD(name)     (*theme_api->name)
#else                               // built into the app (e.g. a PC harness)
static bool HasMissable(void)
{
    return true;
}
static bool HasParts(void)
{
    return true;
}
static bool HasIcons(void)
{
    return true;
}
static bool HasPickTaps(void)
{
    return true;
}
static bool HasOverlay(void)
{
    return true;
}
static bool HasSections(void)
{
    return true;
}
static bool HasPreviews(void)
{
    return true;
}
static bool HasPlayTime(void)
{
    return true;
}
static bool HasScrollPixels(void)
{
    return true;
}
static bool HasPartsView(void)
{
    return true;
}
#define API_FIELD(name)     (name)
#endif

extern const Theme THEME_DS;

// Tells the app (theme API 7) that the top screen never shows the game's background, so it doesn't
// fade it (and redraw the top screen for that) when another game is chosen.
static void TellApp(void)
{
    if (HasPickTaps())
        API_FIELD(Theme_SetFlags)(&THEME_DS, THEME_FLAG_NO_BACKGROUND);
}

// Achievement i's picture: its own if the game has one (and the app can give it), else the trophy.
static const u16 *Icon(int i, bool unlocked)
{
    return HasIcons() ? API_FIELD(Ui_AchievementIcon)(i, unlocked) : Ui_Trophy(unlocked);
}

static bool Missable(int i)     { return HasMissable() && API_FIELD(g_missable)[i]; }

static int PartsDone(int i)     { return HasParts() ? API_FIELD(g_partsDone)[i] : 0; }
static int PartsTotal(int i)    { return HasParts() ? API_FIELD(g_partsTotal)[i] : 0; }

// The sections are shown: the app has them and this theme gave it the Library and Store screens.
static bool Sections(void)      { return HasSections() && API_FIELD(Ui_Sections)(); }
// Home's last position, every game (it opens the Library).
static bool IsAll(int position) { return Sections() && API_FIELD(Ui_IsAll)(position); }

// ---- Colours
static const Color PAPER = { 250, 250, 251 };           // the background: graph paper
static const Color GRID = { 226, 230, 236 };
static const Color INK = { 50, 52, 60 };                // text
static const Color SOFT = { 112, 116, 128 };            // descriptions, locked achievements
static const Color FAINT = { 164, 168, 178 };
static const Color EDGE = { 126, 132, 146 };            // a button's outline
static const Color SHADE = { 204, 208, 216 };           // and its shadow
static const Color SILVER_TOP = { 255, 255, 255 };      // a button: white to silver
static const Color SILVER_BOTTOM = { 210, 215, 224 };
static const Color STRIP_TOP = { 240, 242, 246 };       // the bars along the screens' edges
static const Color STRIP_BOTTOM = { 196, 201, 210 };
static const Color ACCENT = { 28, 116, 228 };           // the favourite colour: the chosen button's edge
static const Color ACCENT_TOP = { 238, 246, 255 };      // and its fill
static const Color ACCENT_BOTTOM = { 190, 220, 252 };
static const Color TRACK = { 216, 220, 228 };           // an empty progress bar
static const Color WHITE = { 255, 255, 255 };
static const Color FACE_BOTTOM = { 236, 239, 244 };     // the clock's face
static const Color ON = { 70, 178, 60 };
static const Color OFF = { 168, 170, 178 };
static const Color OWNED = { 66, 160, 56 };
static const Color BAD = { 206, 50, 40 };
static const Color MISSABLE = { 214, 84, 40 };          // a locked achievement that can be missed for good
static const Color GOOD = { 48, 146, 48 };
static const Color COIN_RIM = { 225, 140, 20 };
static const Color COIN_FACE = { 252, 208, 96 };
static const Color COIN_FACE_OFF = { 226, 228, 234 };
static const Color QR_DARK = { 24, 26, 34 };
#define PAPER_RGB       { 250, 250, 251 }

// ---- Layout
#define GRID_STEP       16
#define STRIP_H         18              // the bars along the top screen's top and bottom
#define FOOT_Y          (SCREEN_HEIGHT - STRIP_H)
#define RADIUS          6
#define LIST_TOP        24              // the bottom screen's buttons, under its title bar
#define LIST_ROWS       4
#define ITEM_X          10
#define ITEM_W          (BOTTOM_WIDTH - 2 * ITEM_X)
#define ITEM_H          42
#define ITEM_PITCH      46
#define ITEM_ICON       32
#define ITEM_TEXT_X     (ITEM_X + 8 + ITEM_ICON + 8)
#define TAB_W           92
#define TAB_H           22
#define TAB_Y           (SCREEN_HEIGHT - TAB_H - 2)
#define TAB_GLYPH       13
#define PAGE_Y          (TAB_Y + 4)
#define COIN_SIZE       11
#define COIN_GAP        4
#define DEPTH_PANEL     -3              // 3D: panels a little behind the screen,
#define DEPTH_CLOCK     2               // the clock a little in front of it,
#define DEPTH_ICON      4               // the games' icons further,
#define DEPTH_POPUP     8               // popups in front of everything

// ---- Pieces

// Graph paper over rows y0 to y1.
static void DrawPaper(gfxScreen_t screen, int y0, int y1)
{
    int w = Draw_Width(screen);
    Draw_Rect(screen, 0, y0, w, y1 - y0, PAPER);
    for (int x = GRID_STEP - 1; x < w; x += GRID_STEP)
        Draw_Rect(screen, x, y0, 1, y1 - y0, GRID);
    for (int y = (y0 / GRID_STEP) * GRID_STEP + GRID_STEP - 1; y < y1; y += GRID_STEP)
        Draw_Rect(screen, 0, y, w, 1, GRID);
}

// A bar across the screen, h tall from y, its line on the side facing the screen's middle.
static void DrawStrip(gfxScreen_t screen, int y, int h, bool top)
{
    Draw_Gradient(screen, y, y + h, STRIP_TOP, STRIP_BOTTOM);
    Draw_Rect(screen, 0, top ? y + h : y - 1, Draw_Width(screen), 1, EDGE);
}

// A silver button; the chosen one edged and tinted in the favourite colour.
static void DrawButton(gfxScreen_t screen, int x, int y, int w, int h, bool chosen)
{
    int in = chosen ? 2 : 1;
    Draw_RoundRect(screen, x, y + 2, w, h, RADIUS, SHADE);
    Draw_RoundRect(screen, x, y, w, h, RADIUS, chosen ? ACCENT : EDGE);
    Draw_RoundRectGradient(screen, x + in, y + in, w - 2 * in, h - 2 * in, RADIUS - in, chosen ? ACCENT_TOP : SILVER_TOP,
                           chosen ? ACCENT_BOTTOM : SILVER_BOTTOM);
}

// A white panel with an outline.
static void DrawPanel(gfxScreen_t screen, int x, int y, int w, int h)
{
    Draw_RoundRect(screen, x, y + 2, w, h, RADIUS, SHADE);
    Draw_RoundRect(screen, x, y, w, h, RADIUS, EDGE);
    Draw_RoundRect(screen, x + 1, y + 1, w - 2, h - 2, RADIUS - 1, WHITE);
}

// A button's name ("A", "SELECT"): white in a dark circle, or a pill if it's longer. Its width.
static int DrawGlyph(gfxScreen_t screen, int x, int y, const char *name)
{
    int tw = Draw_TextWidth(name, 1), w = tw + 8 > TAB_GLYPH + 2 ? tw + 8 : TAB_GLYPH + 2;
    Draw_RoundRect(screen, x, y, w, 15, 7, INK);
    Draw_Text(screen, x + (w - tw) / 2, y + 1, 1, WHITE, name, 0);
    return w;
}

// A small rounded label (points, Unlocked); its width.
static int DrawBadge(gfxScreen_t screen, int x, int y, const char *text, Color fill)
{
    int w = Draw_TextWidth(text, 1) + 10;
    Draw_RoundRect(screen, x, y, w, 15, 4, fill);
    Draw_Text(screen, x + 5, y + 1, 1, WHITE, text, 0);
    return w;
}

static void DrawProgress(gfxScreen_t screen, int x, int y, int w, int h, int done, int total)
{
    Draw_RoundRect(screen, x, y, w, h, h / 2, TRACK);
    if (total > 0 && done > 0)
    {
        int fill = w * done / total;
        Draw_RoundRect(screen, x, y, fill > h ? fill : h, h, h / 2, ACCENT);
    }
}

static void CentredText(gfxScreen_t screen, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, (Draw_Width(screen) - Draw_TextWidth(text, scale)) / 2, y, scale, color, text, 0);
}

static void TextIn(gfxScreen_t screen, int x, int w, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, x + (w - Draw_TextWidth(text, scale)) / 2, y, scale, color, text, 0);
}

// Text word-wrapped to width, each line centred on the screen. Returns the y below it.
static int CentredWrapped(gfxScreen_t screen, int y, int width, int lineHeight, Color color, const char *text)
{
    char line[160];
    while (*text != '\0')
    {
        while (*text == ' ')
            text++;
        int length = (int)strlen(text), take = Draw_TextFit(text, 1, width);
        take = take > (int)sizeof(line) - 1 ? (int)sizeof(line) - 1 : take;
        if (take < length)
        {
            int end = take;
            while (end > 0 && text[end] != ' ')
                end--;
            take = end > 0 ? end : take;
        }
        if (take == 0)
            break;
        memcpy(line, text, take);
        line[take] = '\0';
        CentredText(screen, y, 1, color, line);
        y += lineHeight;
        text += take;
    }
    return y;
}

// A triangle pointing left (dir < 0) or right, centred on (cx, cy), size from tip to base.
static void DrawArrow(gfxScreen_t screen, int cx, int cy, int size, int dir, Color color)
{
    for (int dy = -size; dy <= size; dy++)
    {
        int w = size - (dy < 0 ? -dy : dy) + 1;
        int x = dir < 0 ? cx + size / 2 - w + 1 : cx - size / 2;     // the tip at the side it points to
        Draw_Rect(screen, x, cy + dy, w, 1, color);
    }
}

static void DrawCoin(gfxScreen_t screen, int x, int y, bool bright)
{
    Draw_RoundRect(screen, x, y, COIN_SIZE, COIN_SIZE, COIN_SIZE / 2, bright ? COIN_RIM : FAINT);
    Draw_RoundRect(screen, x + 2, y + 2, COIN_SIZE - 4, COIN_SIZE - 4, (COIN_SIZE - 4) / 2, bright ? COIN_FACE : COIN_FACE_OFF);
}

// "N Play Coins" after a coin (or that they couldn't be read); its width. draw: false measures.
static int DrawCoins(gfxScreen_t screen, int x, int y, Color color, bool draw)
{
    char text[32];
    if (g_coins < 0)
    {
        if (draw)
            Draw_Text(screen, x, y, 1, SOFT, "Couldn't read your Play Coins", 0);
        return Draw_TextWidth("Couldn't read your Play Coins", 1);
    }
    snprintf(text, sizeof(text), "%d Play Coins", g_coins);
    if (draw)
    {
        DrawCoin(screen, x, y + 2, true);
        Draw_Text(screen, x + COIN_SIZE + COIN_GAP, y, 1, color, text, 0);
    }
    return COIN_SIZE + COIN_GAP + Draw_TextWidth(text, 1);
}

// The game (or the store's tile) at row position i.
static const Game *PositionGame(int i)
{
    return i < g_gameCount ? &g_games[i] : &g_storeTile;
}

// A game's icon at size, rounded (a grey square with its title when it has none).
static void DrawGameIcon(gfxScreen_t screen, const Game *g, int x, int y, int size)
{
    int radius = size / 8;
    if (g->hasIcon)
        Draw_IconScaled(screen, x, y, size, radius, g->icon, 0, NULL, 0);
    else
    {
        Draw_RoundRect(screen, x, y, size, size, radius, TRACK);
        Draw_Text(screen, x + (size - Draw_TextWidth("?", 1)) / 2, y + size / 2 - 7, 1, SOFT, "?", 0);
    }
}

// ---- The clock

static const short SINE[60] = {
    0, 107, 213, 316, 416, 512, 602, 685, 761, 828, 887, 935, 974, 1002, 1018, 1024, 1018, 1002, 974, 935,
    887, 828, 761, 685, 602, 512, 416, 316, 213, 107, 0, -107, -213, -316, -416, -512, -602, -685, -761, -828,
    -887, -935, -974, -1002, -1018, -1024, -1018, -1002, -974, -935, -887, -828, -761, -685, -602, -512, -416, -316, -213, -107 };

static int Sin60(int m) { return SINE[((m % 60) + 60) % 60]; }
static int Cos60(int m) { return Sin60(m + 15); }

// A line from (x0, y0) to (x1, y1), thick pixels wide (pixel by pixel, like the DS's own art).
static void DrawLine(gfxScreen_t screen, int x0, int y0, int x1, int y1, int thick, Color color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, error = dx - dy;
    for (;;)
    {
        Draw_Rect(screen, x0 - thick / 2, y0 - thick / 2, thick, thick, color);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * error;
        if (e2 > -dy)
            error -= dy, x0 += sx;
        if (e2 < dx)
            error += dx, y0 += sy;
    }
}

static struct tm s_now;             // what the clock shows
static time_t    s_clockMinute;
static int       s_battery = -1;
static bool      s_charging;

static void ReadClock(void)
{
    time_t now = time(NULL);
    s_now = *gmtime(&now);          // the 3DS's clock is already local time
    s_clockMinute = now / 60;
}

static void DrawClock(gfxScreen_t screen, int cx, int cy, int r)
{
    Draw_RoundRect(screen, cx - r - 2, cy - r, 2 * r + 4, 2 * r + 4, r + 2, SHADE);
    Draw_RoundRect(screen, cx - r - 2, cy - r - 2, 2 * r + 4, 2 * r + 4, r + 2, EDGE);
    Draw_RoundRectGradient(screen, cx - r, cy - r, 2 * r, 2 * r, r, WHITE, FACE_BOTTOM);
    for (int m = 0; m < 60; m += r >= 30 ? 1 : 5)
    {
        int big = m % 5 == 0, outer = r - 4, inner = r - (big ? (r >= 30 ? 10 : 6) : 5);
        int x0 = cx + Sin60(m) * inner / 1024, y0 = cy - Cos60(m) * inner / 1024;
        int x1 = cx + Sin60(m) * outer / 1024, y1 = cy - Cos60(m) * outer / 1024;
        if (big)
            DrawLine(screen, x0, y0, x1, y1, m % 15 == 0 && r >= 30 ? 3 : 2, INK);
        else
            Draw_Rect(screen, x1, y1, 1, 1, FAINT);
    }
    int hour = (s_now.tm_hour % 12) * 5 + s_now.tm_min / 12, minute = s_now.tm_min;
    DrawLine(screen, cx, cy, cx + Sin60(hour) * r * 5 / 10 / 1024, cy - Cos60(hour) * r * 5 / 10 / 1024, r >= 30 ? 4 : 3, INK);
    DrawLine(screen, cx, cy, cx + Sin60(minute) * r * 8 / 10 / 1024, cy - Cos60(minute) * r * 8 / 10 / 1024, r >= 30 ? 3 : 2, INK);
    int dot = r >= 30 ? 8 : 5;
    Draw_RoundRect(screen, cx - dot / 2, cy - dot / 2, dot, dot, dot / 2, ACCENT);
}

static const char *const MONTHS[12] = { "January", "February", "March", "April", "May", "June", "July", "August",
                                        "September", "October", "November", "December" };
static const char *const DAYS[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };

// A small clock with the time and the date beside it, on a panel.
static void DrawClockRow(int x, int y, int w)
{
    char text[40];
    Draw_Depth(DEPTH_PANEL);
    DrawPanel(GFX_TOP, x, y, w, 50);
    Draw_Depth(DEPTH_CLOCK);
    DrawClock(GFX_TOP, x + 27, y + 25, 19);
    Draw_Depth(DEPTH_PANEL);
    strftime(text, sizeof(text), "%H:%M", &s_now);
    Draw_Text(GFX_TOP, x + 56, y + 6, 2, INK, text, 0);
    snprintf(text, sizeof(text), "%s, %s %d", DAYS[s_now.tm_wday], MONTHS[s_now.tm_mon], s_now.tm_mday);
    Draw_Text(GFX_TOP, x + 56 + Draw_TextWidth("00:00", 2) + 12, y + 18, 1, SOFT, text, 0);
}

// ---- The top screen's bars

#define KEY_W           12              // an L or R key in the status bar (rounded square, like Modern's)
#define KEY_H           13
#define SECTION_GAP     2               // between the sections' names (each in a slot as wide as the chosen one's button)
#define SECTION_PAD     5               // inside the chosen one's button
#define SECTION_KEY_GAP 4               // between a key and the names

// A shoulder button's key: its letter on a small dark rounded square (the face buttons stay round).
static void DrawKey(gfxScreen_t screen, int x, int y, const char *letter)
{
    Draw_RoundRect(screen, x, y, KEY_W, KEY_H, 3, INK);
    Draw_Text(screen, x + (KEY_W - Draw_TextWidth(letter, 1) + 1) / 2, y, 1, WHITE, letter, 0);
}

// Home Library Store in the status bar, centred between left and right: the one shown as a small
// button in the favourite colour, the L and R keys that switch them at the ends.
static void DrawSections(int left, int right)
{
    int slotsW = 0;
    for (int i = 0; i < SECTION_COUNT; i++)
        slotsW += Draw_TextWidth(API_FIELD(Ui_SectionName)(i), 1) + 2 * SECTION_PAD;
    int w = 2 * (KEY_W + SECTION_KEY_GAP) + slotsW + (SECTION_COUNT - 1) * SECTION_GAP;
    int x = (left + right - w) / 2;
    DrawKey(GFX_TOP, x, 2, "L");
    DrawKey(GFX_TOP, x + w - KEY_W, 2, "R");
    int sx = x + KEY_W + SECTION_KEY_GAP;
    for (int i = 0; i < SECTION_COUNT; i++)
    {
        const char *name = API_FIELD(Ui_SectionName)(i);
        int  tw = Draw_TextWidth(name, 1), sw = tw + 2 * SECTION_PAD;
        bool shown = i == API_FIELD(g_section);
        if (shown)
        {
            Draw_RoundRect(GFX_TOP, sx, 1, sw, STRIP_H - 2, 4, ACCENT);
            Draw_RoundRectGradient(GFX_TOP, sx + 1, 2, sw - 2, STRIP_H - 4, 3, ACCENT_TOP, ACCENT_BOTTOM);
        }
        Draw_Text(GFX_TOP, sx + SECTION_PAD, 2, 1, shown ? INK : SOFT, name, 0);
        sx += sw + SECTION_GAP;
    }
}

static void DrawStatus(void)
{
    char text[32];
    DrawStrip(GFX_TOP, 0, STRIP_H, true);
    const char *tracker = g_trackerRunning ? "Tracker on" : "Tracker off";
    Draw_RoundRect(GFX_TOP, 6, 5, 8, 8, 4, g_trackerRunning ? ON : OFF);
    Draw_Text(GFX_TOP, 18, 2, 1, INK, tracker, 0);

    s_battery = Ui_Battery(&s_charging);
    const int bx = TOP_WIDTH - 26, by = 4;
    Draw_RoundRect(GFX_TOP, bx, by, 20, 10, 2, EDGE);
    Draw_Rect(GFX_TOP, bx + 20, by + 3, 2, 4, EDGE);
    Draw_Rect(GFX_TOP, bx + 1, by + 1, 18, 8, WHITE);
    if (s_battery > 0)
        Draw_Rect(GFX_TOP, bx + 2, by + 2, 16 * s_battery / 5, 6, s_charging ? ON : ACCENT);
    snprintf(text, sizeof(text), "%02d/%02d  %02d:%02d", s_now.tm_mon + 1, s_now.tm_mday, s_now.tm_hour, s_now.tm_min);
    int dateX = bx - 8 - Draw_TextWidth(text, 1);
    Draw_Text(GFX_TOP, dateX, 2, 1, INK, text, 0);
    if (Sections())
        DrawSections(18 + Draw_TextWidth(tracker, 1), dateX);
}

static void DrawFoot(bool buttons)
{
    char version[24];
    DrawStrip(GFX_TOP, FOOT_Y, STRIP_H, false);
    if (buttons)
    {
        int x = 6 + DrawGlyph(GFX_TOP, 6, FOOT_Y + 2, "X") + 5;
        Draw_Text(GFX_TOP, x, FOOT_Y + 2, 1, INK, "Settings", 0);
    }
    snprintf(version, sizeof(version), "Ver. %s", Update_AppVersion());
    Draw_Text(GFX_TOP, TOP_WIDTH - 8 - Draw_TextWidth(version, 1), FOOT_Y + 2, 1, SOFT, version, 0);
}

// ---- A game on the top screen: a big banner (icon, name, progress), or the store's.

static void DrawBannerOf(const Game *g, bool store, int x, int y, int w, int h)
{
    char text[80];
    Draw_Depth(DEPTH_PANEL);
    DrawPanel(GFX_TOP, x, y, w, h);
    int icon = 64, ix = x + 14, iy = y + (h - icon) / 2, tx = ix + icon + 14, tw = x + w - 14 - tx;
    Draw_Depth(DEPTH_ICON);
    DrawGameIcon(GFX_TOP, g, ix, iy, icon);
    Draw_Depth(DEPTH_PANEL);

    if (store)
    {
        Draw_Text(GFX_TOP, tx, iy + 2, 2, INK, "Store", 0);
        DrawCoins(GFX_TOP, tx, iy + 30, INK, true);
        int count = Store_Count();
        if (count > 0)
            snprintf(text, sizeof(text), "%d of %d items bought", Store_OwnedCount(), count);
        else
            snprintf(text, sizeof(text), "Nothing for sale yet");
        Draw_Text(GFX_TOP, tx, iy + 48, 1, SOFT, text, 0);
        return;
    }
    Ui_EllipsizeScaled(text, sizeof(text), g->title, tw, 2);
    Draw_Text(GFX_TOP, tx, iy, 2, INK, text, 0);
    if (g->total > 0 && g->unlocked == g->total)
        snprintf(text, sizeof(text), "All %d achievements unlocked", g->total);
    else
        snprintf(text, sizeof(text), "%d of %d achievements unlocked", g->unlocked, g->total);
    Draw_Text(GFX_TOP, tx, iy + 26, 1, SOFT, text, 0);
    DrawProgress(GFX_TOP, tx, iy + 44, tw, 7, g->unlocked, g->total);
    snprintf(text, sizeof(text), "%d / %d points", g->earned, g->points);
    Draw_Text(GFX_TOP, tx, iy + 54, 1, INK, text, 0);
}

static void DrawBanner(int position, int x, int y, int w, int h)
{
    DrawBannerOf(PositionGame(position), Ui_IsStore(position), x, y, w, h);
}

// The arrows at the top screen's sides when there are more games that way.
static void DrawArrows(bool left, bool right, int y)
{
    if (left)
        DrawArrow(GFX_TOP, 7, y, 6, -1, ACCENT);
    if (right)
        DrawArrow(GFX_TOP, TOP_WIDTH - 8, y, 6, 1, ACCENT);
}

// (With the sections, a game open in Home goes along Home's games, not to every game after them.)
static void DrawSideArrows(int position, int y)
{
    DrawArrows(position > 0, position < (Sections() ? API_FIELD(Ui_HomeGames)() : Ui_RowPositions()) - 1, y);
}

// The highlighted game's details beside the clock: its icon and name, its achievements and points,
// the latest unlocks (the store: the Play Coins there are, what's been bought, how coins come).
// game: g's index in g_games for when it was last played (shown with the sections), or -1.
static void DrawDetailsOf(const Game *g, bool store, int game, int x, int y, int w, int h)
{
    char text[96];
    const int sx = x + 10, sw = w - 20, tx = x + 68, tw = x + w - 10 - tx;

    Draw_Depth(DEPTH_PANEL);
    DrawPanel(GFX_TOP, x, y, w, h);
    Draw_Depth(DEPTH_ICON);
    DrawGameIcon(GFX_TOP, g, x + 10, y + 10, 48);
    Draw_Depth(DEPTH_PANEL);
    if (store)
    {
        int count = Store_Count();
        Draw_Text(GFX_TOP, tx, y + 12, 2, INK, "Store", 0);
        DrawCoins(GFX_TOP, tx, y + 38, INK, true);
        if (count > 0)
            snprintf(text, sizeof(text), "%d of %d items bought", Store_OwnedCount(), count);
        else
            snprintf(text, sizeof(text), "Nothing for sale yet");
        Draw_Text(GFX_TOP, sx, y + 72, 1, INK, text, 0);
        snprintf(text, sizeof(text), "Achievements earn %d Play Coins for every %d points, given when you open the app.",
                 REWARD_COINS, REWARD_POINTS);
        Ui_DrawWrapped(GFX_TOP, sx, y + 92, sw, LINE_H + 4, SOFT, text, 4);
        return;
    }

    // Its name beside the icon: large if it fits, else small on one line, else in two (with the
    // sections, higher up, when it was last played under it, and higher still with how long it's
    // been played under that, when the app knows: theme API 13).
    bool played = game >= 0 && Sections();
    char playTime[32] = "";
    if (played && HasPlayTime())
        API_FIELD(Ui_PlayTime)(game, playTime, sizeof(playTime));
    bool both = playTime[0] != '\0';
    if (Draw_TextWidth(g->title, 2) <= tw)
        Draw_Text(GFX_TOP, tx, y + (both ? 5 : played ? 11 : 18), 2, INK, g->title, 0);
    else if (Draw_TextWidth(g->title, 1) <= tw)
        Draw_Text(GFX_TOP, tx, y + (both ? 12 : played ? 18 : 27), 1, INK, g->title, 0);
    else
        Ui_DrawWrapped(GFX_TOP, tx, y + (both ? 1 : played ? 8 : 18), tw, both ? LINE_H + 2 : LINE_H + 4, INK, g->title, 2);
    if (played)
    {
        char when[32], line[48];
        API_FIELD(Ui_LastPlayed)(game, when, sizeof(when));
        snprintf(line, sizeof(line), "Last played: %s", when);
        Ui_Ellipsize(text, sizeof(text), line, tw);
        Draw_Text(GFX_TOP, tx, y + (both ? 32 : 42), 1, SOFT, text, 0);
    }
    if (both)
    {
        char line[48];
        snprintf(line, sizeof(line), "Play time: %s", playTime);
        Ui_Ellipsize(text, sizeof(text), line, tw);
        Draw_Text(GFX_TOP, tx, y + 46, 1, SOFT, text, 0);
    }

    snprintf(text, sizeof(text), "%d / %d", g->unlocked, g->total);
    Draw_Text(GFX_TOP, sx, y + 64, 1, SOFT, "Achievements", 0);
    Draw_Text(GFX_TOP, sx + sw - Draw_TextWidth(text, 1), y + 64, 1, INK, text, 0);
    DrawProgress(GFX_TOP, sx, y + 80, sw, 6, g->unlocked, g->total);
    snprintf(text, sizeof(text), "%d / %d", g->earned, g->points);
    Draw_Text(GFX_TOP, sx, y + 88, 1, SOFT, "Points", 0);
    Draw_Text(GFX_TOP, sx + sw - Draw_TextWidth(text, 1), y + 88, 1, INK, text, 0);
    DrawProgress(GFX_TOP, sx, y + 104, sw, 6, g->earned, g->points);

    Draw_Text(GFX_TOP, sx, y + 114, 1, SOFT, "Recently unlocked", 0);
    if (g_recentCount == 0)
        Draw_Text(GFX_TOP, sx, y + 132, 1, FAINT, "None yet", 0);
    for (int k = 0; k < g_recentCount; k++)
    {
        int i = g_recent[k], ry = y + 130 + 19 * k;
        Draw_TrophyScaled(GFX_TOP, sx, ry, 17, Icon(i, true));
        snprintf(text, sizeof(text), "%u pts", g_points[i]);
        int bw = Draw_TextWidth(text, 1) + 10, bx = sx + sw - bw;
        DrawBadge(GFX_TOP, bx, ry + 1, text, ACCENT);
        char name[80];
        Ui_Ellipsize(name, sizeof(name), g_names[i], bx - 8 - (sx + 24));
        Draw_Text(GFX_TOP, sx + 24, ry + 1, 1, INK, name, 0);
    }
}

static void DrawDetailsPanel(int position, int x, int y, int w, int h)
{
    DrawDetailsOf(PositionGame(position), Ui_IsStore(position), Sections() ? position : -1, x, y, w, h);
}

// Every game (Home's last position, with the sections): a grey square of little white squares, size
// pixels across.
static void DrawAllIcon(gfxScreen_t screen, int x, int y, int size)
{
    int radius = size / 8, cell = size * 8 / 40, step = size * 12 / 40;
    int gx = x + (size - (2 * step + cell)) / 2, gy = y + (size - (2 * step + cell)) / 2;
    Draw_RoundRect(screen, x, y, size, size, radius, EDGE);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            Draw_RoundRect(screen, gx + c * step, gy + r * step, cell, cell, 2, WHITE);
}

// Every game added up, beside the clock: achievements, points, how many are complete or not started,
// and where the rest of the games are.
static void DrawAllPanel(int x, int y, int w, int h)
{
    char     text[128];
    UiTotals all;
    const int sx = x + 10, sw = w - 20, tx = x + 68;
    int notStarted = 0;
    for (int i = 0; i < g_gameCount; i++)
        notStarted += g_games[i].unlocked == 0;
    Ui_Totals(&all);

    Draw_Depth(DEPTH_PANEL);
    DrawPanel(GFX_TOP, x, y, w, h);
    Draw_Depth(DEPTH_ICON);
    DrawAllIcon(GFX_TOP, x + 10, y + 10, 48);
    Draw_Depth(DEPTH_PANEL);
    Draw_Text(GFX_TOP, tx, y + 11, 2, INK, "All games", 0);
    snprintf(text, sizeof(text), "%d game%s, %d complete", g_gameCount, g_gameCount == 1 ? "" : "s", all.complete);
    Draw_Text(GFX_TOP, tx, y + 42, 1, SOFT, text, 0);

    snprintf(text, sizeof(text), "%d / %d", all.unlocked, all.total);
    Draw_Text(GFX_TOP, sx, y + 64, 1, SOFT, "Achievements", 0);
    Draw_Text(GFX_TOP, sx + sw - Draw_TextWidth(text, 1), y + 64, 1, INK, text, 0);
    DrawProgress(GFX_TOP, sx, y + 80, sw, 6, all.unlocked, all.total);
    snprintf(text, sizeof(text), "%d / %d", all.earned, all.points);
    Draw_Text(GFX_TOP, sx, y + 88, 1, SOFT, "Points", 0);
    Draw_Text(GFX_TOP, sx + sw - Draw_TextWidth(text, 1), y + 88, 1, INK, text, 0);
    DrawProgress(GFX_TOP, sx, y + 104, sw, 6, all.earned, all.points);

    Draw_Text(GFX_TOP, sx, y + 114, 1, SOFT, "Not started", 0);
    snprintf(text, sizeof(text), "%d of %d", notStarted, g_gameCount);
    Draw_Text(GFX_TOP, sx + sw - Draw_TextWidth(text, 1), y + 114, 1, INK, text, 0);
    snprintf(text, sizeof(text), "Home shows the %d played most recently. The Library has them all.", HOME_GAMES);
    Ui_DrawWrapped(GFX_TOP, sx, y + 136, sw, LINE_H + 4, FAINT, text, 2);
}

// The top screen's page: graph paper, the status bar, and the foot (X Settings while buttons).
static void DrawPage0(bool buttons)
{
    ReadClock();
    Draw_Depth(0);
    DrawPaper(GFX_TOP, 0, SCREEN_HEIGHT);
    DrawStatus();
    DrawFoot(buttons);
}

// The big clock on the left while something is being chosen, the time and date under it.
static void DrawClockSide(void)
{
    char text[16];
    Draw_Depth(DEPTH_CLOCK);
    DrawClock(GFX_TOP, 64, 86, 46);
    strftime(text, sizeof(text), "%H:%M", &s_now);
    TextIn(GFX_TOP, 14, 100, 146, 2, INK, text);
    snprintf(text, sizeof(text), "%02d/%02d", s_now.tm_mon + 1, s_now.tm_mday);
    TextIn(GFX_TOP, 14, 100, 174, 1, SOFT, text);
}

#define SIDE_X          128             // the panel beside the clock
#define SIDE_Y          26
#define SIDE_W          (TOP_WIDTH - SIDE_X - 8)
#define SIDE_H          (FOOT_Y - SIDE_Y - 8)

static void DrawTop(int selected, int heroLevel)
{
    TellApp();
    (void)heroLevel;
    DrawPage0(true);

    if (g_gameCount == 0)
    {
        Draw_Depth(DEPTH_PANEL);
        DrawPanel(GFX_TOP, 20, 60, TOP_WIDTH - 40, 80);
        CentredText(GFX_TOP, 80, 1, INK, "No games with achievements found.");
        CentredText(GFX_TOP, 100, 1, SOFT, "Definitions go in /achievements/<TitleID>/definitions.txt");
        return;
    }
    if (g_picking)
    {
        // Choosing a game: the clock, and the highlighted game's details beside it.
        DrawClockSide();
        if (IsAll(selected))
            DrawAllPanel(SIDE_X, SIDE_Y, SIDE_W, SIDE_H);
        else
            DrawDetailsPanel(selected, SIDE_X, SIDE_Y, SIDE_W, SIDE_H);
        return;
    }
    // A game open: it as a big banner, the clock under it.
    DrawBanner(selected, 16, 28, TOP_WIDTH - 32, 112);
    DrawClockRow(16, 152, TOP_WIDTH - 32);
    Draw_Depth(DEPTH_CLOCK);
    DrawSideArrows(selected, 84);
}

// ---- Bottom screen

// The prompts (g_tabs) as small buttons in the bottom corners; the one being touched is chosen.
static void DrawTabs(void)
{
    for (int side = TAB_LEFT; side <= TAB_RIGHT; side++)
    {
        const UiTab *t = &g_tabs[side];
        if (t->key == 0)
            continue;
        int x = side == TAB_LEFT ? 4 : BOTTOM_WIDTH - 4 - TAB_W;
        DrawButton(GFX_BOTTOM, x, TAB_Y, TAB_W, TAB_H, g_tabPressed == side);
        int lw = Draw_TextWidth(t->label, 1), gw = Draw_TextWidth(t->button, 1) + 8 > 15 ? Draw_TextWidth(t->button, 1) + 8 : 15;
        int gx = x + (TAB_W - gw - 4 - lw) / 2;
        DrawGlyph(GFX_BOTTOM, gx, TAB_Y + 4, t->button);
        Draw_Text(GFX_BOTTOM, gx + gw + 4, TAB_Y + 4, 1, INK, t->label, 0);
    }
}

// "5 / 97" between the tabs.
static void DrawPage(int n, int count)
{
    char text[24];
    snprintf(text, sizeof(text), "%d / %d", n, count);
    CentredText(GFX_BOTTOM, PAGE_Y, 1, SOFT, text);
}

// The bottom screen's title bar.
static void DrawTitle(const char *title, const char *right)
{
    DrawStrip(GFX_BOTTOM, 0, STRIP_H, true);
    CentredText(GFX_BOTTOM, 2, 1, INK, title);
    if (right != NULL)
        Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - 8 - Draw_TextWidth(right, 1), 2, 1, SOFT, right, 0);
}

static void DrawItem(int i, int y)
{
    char points[16], text[96];
    bool unlocked = g_unlocked[i];

    DrawButton(GFX_BOTTOM, ITEM_X, y, ITEM_W, ITEM_H, i == g_selected);
    Draw_TrophyScaled(GFX_BOTTOM, ITEM_X + 8, y + (ITEM_H - ITEM_ICON) / 2, ITEM_ICON, Icon(i, unlocked));
    snprintf(points, sizeof(points), "%u pts", g_points[i]);
    int bw = Draw_TextWidth(points, 1) + 10, bx = ITEM_X + ITEM_W - 8 - bw;
    DrawBadge(GFX_BOTTOM, bx, y + 5, points, unlocked ? ACCENT : FAINT);
    if (PartsTotal(i) > 0 && !unlocked)
    {
        char parts[12];
        snprintf(parts, sizeof(parts), "%d/%d", PartsDone(i), PartsTotal(i));
        bx -= Draw_TextWidth(parts, 1) + 10 + 4;
        DrawBadge(GFX_BOTTOM, bx, y + 5, parts, ACCENT);
    }
    if (Missable(i) && !unlocked)
    {
        bx -= Draw_TextWidth("Missable", 1) + 10 + 4;
        DrawBadge(GFX_BOTTOM, bx, y + 5, "Missable", MISSABLE);
    }
    Ui_Ellipsize(text, sizeof(text), g_names[i], bx - 8 - ITEM_TEXT_X);
    Draw_Text(GFX_BOTTOM, ITEM_TEXT_X, y + 5, 1, unlocked ? INK : SOFT, text, 0);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    Ui_Ellipsize(text, sizeof(text), description, ITEM_X + ITEM_W - 8 - ITEM_TEXT_X);
    Draw_Text(GFX_BOTTOM, ITEM_TEXT_X, y + 23, 1, SOFT, text, 0);
}

static void DrawList(int game, int scroll, bool loaded)
{
    char right[16];
    const Game *g = &g_games[game];
    snprintf(right, sizeof(right), "%d/%d", g->unlocked, g->total);
    DrawTitle("Achievements", right);
    if (g_count == 0)
    {
        if (loaded)
            CentredText(GFX_BOTTOM, 90, 1, SOFT, "No achievements for this game.");
    }
    else
    {
        Draw_ClipRows(STRIP_H + 1, LIST_TOP + LIST_ROWS * ITEM_PITCH);
        int first = scroll / ITEM_PITCH, y = LIST_TOP - scroll % ITEM_PITCH;
        for (int i = first; i < g_count && y < TAB_Y; i++, y += ITEM_PITCH)
            DrawItem(i, y);
        Draw_ClipRows(0, SCREEN_HEIGHT);
        DrawPage(g_selected + 1, g_count);
    }
    DrawTabs();
}

// Which of achievement i's parts show, in rows lines from top (theme API 15: the app scrolls them past
// the room), else the first ones: true when the last one shown is to say how many more there are.
static bool PartsShown(int i, int parts, int rows, int top, int line, PartsView *v)
{
    if (HasPartsView())
    {
        API_FIELD(Ui_PartsView)(i, rows, top, line, v);
        return false;
    }
    PartsView_Make(parts, rows, 0, v);
    return v->lines > v->rows;
}

// An achievement done in parts, under its description: how many are done, then each part, bright when done
// (two columns when one isn't enough, left to right; past the room they scroll, with which ones show
// at the right of the heading).
static void DrawParts(int i, int x, int y, int width, int bottom)
{
    char text[64];
    int  parts = PartsTotal(i), first = API_FIELD(g_partFirst)[i], line = LINE_H + 3;

    snprintf(text, sizeof(text), "Parts: %d of %d done", PartsDone(i), parts);
    Draw_Text(GFX_BOTTOM, x, y, 1, INK, text, 0);
    int top = y + line + 2, rows = (bottom - top) / line;
    if (rows < 1)
        return;
    PartsView v;
    bool more = PartsShown(i, parts, rows, top, line, &v);
    if (!more && v.lines > v.rows)
    {
        snprintf(text, sizeof(text), "%d-%d of %d", v.first + 1, v.first + v.count, parts);
        Draw_Text(GFX_BOTTOM, x + width - Draw_TextWidth(text, 1), y, 1, SOFT, text, 0);
    }
    int columnW = width / v.columns;
    for (int k = 0; k < v.count; k++)
    {
        int  part = first + v.first + k;
        bool last = more && k == v.count - 1;
        if (last)
            snprintf(text, sizeof(text), "and %d more", parts - v.first - k);
        else
            Ui_Ellipsize(text, sizeof(text), API_FIELD(g_partNames)[part], columnW - 8);
        Draw_Text(GFX_BOTTOM, x + (k % v.columns) * columnW, top + (k / v.columns) * line, 1,
                  !last && API_FIELD(g_partDone)[part] ? GOOD : SOFT, text, 0);
    }
}

static void DrawDetails(void)
{
    char text[24];
    int i = g_selected;
    bool unlocked = g_unlocked[i];
    const int x = 10, w = BOTTOM_WIDTH - 20;

    DrawTitle("Achievement", NULL);
    DrawPanel(GFX_BOTTOM, x, LIST_TOP, w, TAB_Y - 6 - LIST_TOP);
    Draw_TrophyIcon(GFX_BOTTOM, x + 10, LIST_TOP + 10, Icon(i, unlocked));
    int bx = x + 10 + ICON_SIZE + 12;
    int bw = DrawBadge(GFX_BOTTOM, bx, LIST_TOP + 14, unlocked ? "Unlocked" : "Locked", unlocked ? ACCENT : FAINT);
    if (Missable(i))
        DrawBadge(GFX_BOTTOM, bx + bw + 4, LIST_TOP + 14, "Missable", unlocked ? FAINT : MISSABLE);
    snprintf(text, sizeof(text), "%u points", g_points[i]);
    Draw_Text(GFX_BOTTOM, bx, LIST_TOP + 36, 1, INK, text, 0);
    int y = Ui_DrawWrapped(GFX_BOTTOM, x + 10, LIST_TOP + 10 + ICON_SIZE + 10, w - 20, LINE_H + 4, INK, g_names[i], 3);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    int bottom = TAB_Y - 12, room = (bottom - (y + 6)) / (LINE_H + 3);
    y = Ui_DrawWrapped(GFX_BOTTOM, x + 10, y + 6, w - 20, LINE_H + 3, SOFT, description,
                       PartsTotal(i) > 0 && room > 3 ? 3 : room);
    if (PartsTotal(i) > 0)
        DrawParts(i, x + 10, y + 6, w - 20, bottom);
    DrawPage(i + 1, g_count);
    DrawTabs();
}

// ---- Choosing a game on the bottom screen

// Choosing a game: the games (and the store) as a grid of buttons, two across, the highlighted one
// in the favourite colour; it scrolls a row at a time to keep that one shown.
#define GRID_W          ((BOTTOM_WIDTH - 24) / 2)
#define GRID_H          56
#define GRID_PITCH      (GRID_H + 8)
#define GRID_ROWS       3

// The first row shown with position game highlighted.
static int GridFirstRow(int game)
{
    int firstRow = game / 2 - 1, lastRow = (Ui_RowPositions() + 1) / 2 - GRID_ROWS;
    firstRow = firstRow > lastRow ? lastRow : firstRow;
    return firstRow < 0 ? 0 : firstRow;
}

// The position whose button is at x, y with position game highlighted, or -1 (a button's tap
// area reaches halfway into the gaps around it).
static int ButtonUnder(int game, int x, int y)
{
    int c = (x - 4) / (GRID_W + 8), r = (y - 6) / GRID_PITCH;
    if (x < 4 || y < 6 || c > 1 || r >= GRID_ROWS)
        return -1;
    int i = (GridFirstRow(game) + r) * 2 + c;
    return i < Ui_RowPositions() ? i : -1;
}

static void DrawGrid(int game)
{
    char text[80];
    const int w = GRID_W, h = GRID_H, pitch = GRID_PITCH, rows = GRID_ROWS;
    int count = Ui_RowPositions(), firstRow = GridFirstRow(game);
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < 2; c++)
        {
            int i = (firstRow + r) * 2 + c;
            if (i >= count)
                continue;
            int x = 8 + c * (w + 8), y = 10 + r * pitch;
            if (IsAll(i))
            {
                // Every game (it opens the Library): their achievements added up.
                UiTotals all;
                Ui_Totals(&all);
                DrawButton(GFX_BOTTOM, x, y, w, h, i == game);
                DrawAllIcon(GFX_BOTTOM, x + 8, y + 8, 40);
                snprintf(text, sizeof(text), "All %d games", g_gameCount);
                Ui_DrawWrapped(GFX_BOTTOM, x + 54, y + 8, w - 60, LINE_H + 3, INK, text, 2);
                snprintf(text, sizeof(text), "%d/%d", all.unlocked, all.total);
                Draw_Text(GFX_BOTTOM, x + w - 8 - Draw_TextWidth(text, 1), y + h - 18, 1, SOFT, text, 0);
                continue;
            }
            const Game *g = PositionGame(i);
            DrawButton(GFX_BOTTOM, x, y, w, h, i == game);
            DrawGameIcon(GFX_BOTTOM, g, x + 8, y + 8, 40);
            Ui_DrawWrapped(GFX_BOTTOM, x + 54, y + 8, w - 60, LINE_H + 3, INK, Ui_IsStore(i) ? "Store" : g->title, 2);
            if (Ui_IsStore(i) && g_coins >= 0)
            {
                snprintf(text, sizeof(text), "%d", g_coins);
                DrawCoin(GFX_BOTTOM, x + 54, y + 28, true);
                Draw_Text(GFX_BOTTOM, x + 54 + COIN_SIZE + COIN_GAP, y + 26, 1, SOFT, text, 0);
            }
            else if (!Ui_IsStore(i))
            {
                snprintf(text, sizeof(text), "%d/%d", g->unlocked, g->total);
                Draw_Text(GFX_BOTTOM, x + w - 8 - Draw_TextWidth(text, 1), y + h - 18, 1, SOFT, text, 0);
            }
        }
    DrawTabs();
}

// ---- The store, open

// What unlocks store item i (an item finishing games unlocks: theme API 10), or NULL if it isn't
// locked. An older app has none.
static const char *Needs(int i)
{
#ifdef THEME_MODULE
    if (theme_api->version < 10 || theme_api->size < THEME_API_SIZE_10)
        return NULL;
    return theme_api->Store_Needs(i);
#else
    return Store_Needs(i);
#endif
}

// One item: a locked one has a grey "Locked" badge, and what unlocks it in place of its description.
static void DrawStoreItem(int i, int y)
{
    const StoreItem *item = Store_Item(i);
    bool owned = Store_Owned(i);
    const char *needs = Needs(i);
    char text[96];
    int  right = ITEM_X + ITEM_W - 8, priceX;

    DrawButton(GFX_BOTTOM, ITEM_X, y, ITEM_W, ITEM_H, i == g_selected);
    Draw_TrophyScaled(GFX_BOTTOM, ITEM_X + 8, y + (ITEM_H - ITEM_ICON) / 2, ITEM_ICON, Ui_StoreIcon(i));
    if (owned)
    {
        priceX = right - (Draw_TextWidth("Owned", 1) + 10);
        DrawBadge(GFX_BOTTOM, priceX, y + 5, "Owned", OWNED);
    }
    else if (needs != NULL)
    {
        priceX = right - (Draw_TextWidth("Locked", 1) + 10);
        DrawBadge(GFX_BOTTOM, priceX, y + 5, "Locked", OFF);
    }
    else if (item->price == 0)
    {
        priceX = right - Draw_TextWidth("Free", 1);
        Draw_Text(GFX_BOTTOM, priceX, y + 5, 1, INK, "Free", 0);
    }
    else
    {
        bool affordable = g_coins >= item->price;
        snprintf(text, sizeof(text), "%d", item->price);
        priceX = right - Draw_TextWidth(text, 1) - COIN_GAP - COIN_SIZE;
        DrawCoin(GFX_BOTTOM, priceX, y + 7, affordable);
        Draw_Text(GFX_BOTTOM, priceX + COIN_SIZE + COIN_GAP, y + 5, 1, affordable ? INK : FAINT, text, 0);
    }
    Ui_Ellipsize(text, sizeof(text), item->name, priceX - 8 - ITEM_TEXT_X);
    Draw_Text(GFX_BOTTOM, ITEM_TEXT_X, y + 5, 1, owned ? SOFT : INK, text, 0);
    Ui_Ellipsize(text, sizeof(text), needs != NULL ? needs : item->description, ITEM_X + ITEM_W - 8 - ITEM_TEXT_X);
    Draw_Text(GFX_BOTTOM, ITEM_TEXT_X, y + 23, 1, needs != NULL ? ACCENT : SOFT, text, 0);
}

static void DrawStoreList(int scroll, bool loaded)
{
    char text[96];
    DrawTitle("Store", NULL);
    if (g_coins >= 0)
        DrawCoins(GFX_BOTTOM, BOTTOM_WIDTH - 8 - DrawCoins(GFX_BOTTOM, 0, 0, INK, false), 2, INK, true);
    if (g_count == 0)
    {
        if (loaded)
        {
            DrawPanel(GFX_BOTTOM, 10, LIST_TOP + 10, BOTTOM_WIDTH - 20, 120);
            CentredText(GFX_BOTTOM, LIST_TOP + 24, 2, INK, "Nothing for sale yet");
            int y = CentredWrapped(GFX_BOTTOM, LIST_TOP + 60, BOTTOM_WIDTH - 50, 16, SOFT,
                                   "Things to spend your Play Coins on will show up here in an update.");
            snprintf(text, sizeof(text), "Achievements earn %d for every %d points.", REWARD_COINS, REWARD_POINTS);
            CentredWrapped(GFX_BOTTOM, y + 6, BOTTOM_WIDTH - 50, 16, FAINT, text);
        }
    }
    else
    {
        Draw_ClipRows(STRIP_H + 1, LIST_TOP + LIST_ROWS * ITEM_PITCH);
        int first = scroll / ITEM_PITCH, y = LIST_TOP - scroll % ITEM_PITCH;
        for (int i = first; i < g_count && y < TAB_Y; i++, y += ITEM_PITCH)
            DrawStoreItem(i, y);
        Draw_ClipRows(0, SCREEN_HEIGHT);
        DrawPage(g_selected + 1, g_count);
    }
    DrawTabs();
}

extern const Theme THEME_DS;

static void DrawBottom(int game, int scroll, bool details, bool loaded)
{
    if (g_picking && HasPickTaps())
        API_FIELD(Theme_PickTaps)(&THEME_DS, ButtonUnder);      // a tap on a game's button chooses it
    DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
    if (game >= g_gameCount && !Ui_IsStore(game) && !(g_gameCount > 0 && IsAll(game)))
        return;
    if (g_picking)
        DrawGrid(game);
    else if (Ui_IsStore(game))
        DrawStoreList(scroll, loaded);
    else if (details)
        DrawDetails();
    else
        DrawList(game, scroll, loaded);
}

// ---- The Library and the Store as sections (theme API 11): Home, Library and Store in the status
// bar, L and R switch them. The Library: the clock and the highlighted game's details on top; below, a
// search field and a sort button over a grid of every game's small button (or the sort and filter
// sheet). The Store: the clock and the highlighted item on top, its list below.

#define LIB_TOOL_Y      22              // the search field and the sort button
#define LIB_TOOL_H      20
#define LIB_SEARCH_X    8
#define LIB_SEARCH_W    176
#define LIB_SORT_X      (LIB_SEARCH_X + LIB_SEARCH_W + 6)
#define LIB_SORT_W      (BOTTOM_WIDTH - 8 - LIB_SORT_X)
#define LIB_COLS        5               // the grid of games
#define LIB_ROWS        3
#define LIB_CELL_W      56
#define LIB_CELL_H      50
#define LIB_PITCH_X     61
#define LIB_PITCH_Y     56
#define LIB_GRID_X      ((BOTTOM_WIDTH - (LIB_COLS - 1) * LIB_PITCH_X - LIB_CELL_W) / 2)
#define LIB_GRID_Y      (LIB_TOOL_Y + LIB_TOOL_H + 6)
#define LIB_ICON        32
#define SORT_TOP        (STRIP_H + 22)  // the sheet's lines: two columns of buttons
#define SORT_PITCH      30
#define SORT_LINE_H     25
#define SORT_COL_W      146
#define SORT_COL_X(c)   (10 + (c) * (SORT_COL_W + 8))

// Every game the Library shows (g_library), its count, the highlighted one, the first row shown.
#define LIB_COUNT       API_FIELD(g_libraryCount)
#define LIB_SELECTED    API_FIELD(g_librarySelected)
#define LIB_TOP         API_FIELD(g_libraryTop)
#define LIB_GAME(i)     API_FIELD(g_library)[i]
#define LIB_QUERY       API_FIELD(g_libraryQuery)

// The Library's top screen; also while that game is open (its banner and the clock under it).
static void DrawLibraryTop(int game, int heroLevel)
{
    (void)heroLevel;
    TellApp();
    DrawPage0(true);
    if (game < 0)
    {
        Draw_Depth(DEPTH_PANEL);
        DrawPanel(GFX_TOP, 20, 60, TOP_WIDTH - 40, 80);
        CentredText(GFX_TOP, 80, 1, INK, LIB_QUERY[0] != '\0' ? "No games match your search." : "No games to show.");
        CentredText(GFX_TOP, 100, 1, SOFT, LIB_QUERY[0] != '\0' ? "B clears the search." : "SELECT changes what's shown.");
        return;
    }
    if (g_picking)
    {
        DrawClockSide();
        DrawDetailsOf(&g_games[game], false, game, SIDE_X, SIDE_Y, SIDE_W, SIDE_H);
        return;
    }
    DrawBannerOf(&g_games[game], false, 16, 28, TOP_WIDTH - 32, 112);
    DrawClockRow(16, 152, TOP_WIDTH - 32);
    Draw_Depth(DEPTH_CLOCK);
    DrawArrows(LIB_SELECTED > 0, LIB_SELECTED < LIB_COUNT - 1, 84);
}

// The Store's top screen: the clock, and the item highlighted in its list (or the store itself
// until its items are shown).
// A theme's picture (theme API 12) at the left of a panel (x, y, h high), with a thin edge; the
// text beside it starts at *textX. Store item i's (store) or the settings' theme list's line i.
// False if the app can't give pictures or there's none.
#define PREVIEW_W       180
#define PREVIEW_H       108
static bool DrawPreviewIn(bool store, int i, int x, int y, int h, int *textX)
{
    *textX = x + 12 + PREVIEW_W + 14;
    if (!HasPreviews())
        return false;
    int px = x + 12, py = y + (h - PREVIEW_H) / 2;
    Draw_Depth(DEPTH_ICON);
    bool shown = store ? API_FIELD(Ui_DrawStorePreview)(GFX_TOP, i, px, py, PREVIEW_W, PREVIEW_H)
                       : API_FIELD(Ui_DrawThemePreview)(GFX_TOP, i, px, py, PREVIEW_W, PREVIEW_H);
    if (shown)
        Draw_RoundRing(GFX_TOP, px - 2, py - 2, PREVIEW_W + 4, PREVIEW_H + 4, 3, 2, EDGE, 16);
    Draw_Depth(DEPTH_PANEL);
    return shown;
}

// A theme for sale with the app's pictures: one panel across the screen, its picture (else its
// icon) at the left, its name, price and what it is beside it.
static void DrawStoreItemPicture(const StoreItem *item)
{
    char text[96];
    const int x = 8, y = SIDE_Y, w = TOP_WIDTH - 16, h = SIDE_H;
    Draw_Depth(DEPTH_PANEL);
    DrawPanel(GFX_TOP, x, y, w, h);
    int tx;
    if (!DrawPreviewIn(true, g_selected, x, y, h, &tx))
    {
        Draw_Depth(DEPTH_ICON);
        Draw_IconScaled(GFX_TOP, x + 12 + (PREVIEW_W - 48) / 2, y + (h - 48) / 2, 48, 6, Ui_StoreIcon(g_selected), 0, NULL, 0);
        Draw_Depth(DEPTH_PANEL);
    }
    const int tw = x + w - 12 - tx;
    int ty = Ui_DrawWrappedScaled(GFX_TOP, tx, y + 12, tw, 2 * LINE_H, 2, INK, item->name, 2) + 6;
    const char *needs = Needs(g_selected);
    if (Store_Owned(g_selected))
        DrawBadge(GFX_TOP, tx, ty, "Owned", OWNED);
    else if (needs != NULL)
        DrawBadge(GFX_TOP, tx, ty, "Locked", OFF);
    else if (item->price == 0)
        Draw_Text(GFX_TOP, tx, ty, 1, INK, "Free", 0);
    else
    {
        bool affordable = g_coins >= item->price;
        DrawCoin(GFX_TOP, tx, ty + 2, affordable);
        snprintf(text, sizeof(text), "%d Play Coins", item->price);
        Draw_Text(GFX_TOP, tx + COIN_SIZE + COIN_GAP, ty, 1, affordable ? INK : FAINT, text, 0);
    }
    ty += 24;
    if (needs != NULL && !Store_Owned(g_selected))
        ty = Ui_DrawWrapped(GFX_TOP, tx, ty, tw, LINE_H + 4, ACCENT, needs, 2) + 4;
    Ui_DrawWrapped(GFX_TOP, tx, ty, tw, LINE_H + 4, SOFT, item->description, (y + h - 26 - ty) / (LINE_H + 4));
    snprintf(text, sizeof(text), "%d / %d", g_selected + 1, g_count);
    Draw_Text(GFX_TOP, x + w - 10 - Draw_TextWidth(text, 1), y + h - 20, 1, FAINT, text, 0);
}

static void DrawStoreTop(int heroLevel)
{
    char text[96];
    (void)heroLevel;
    TellApp();
    DrawPage0(true);
    const StoreItem *item = g_count > 0 ? Store_Item(g_selected) : NULL;
    if (item != NULL && item->theme != NULL && HasPreviews())
    {
        DrawStoreItemPicture(item);
        return;
    }
    DrawClockSide();
    if (item == NULL)
    {
        DrawDetailsOf(&g_storeTile, true, -1, SIDE_X, SIDE_Y, SIDE_W, SIDE_H);
        return;
    }
    const int x = SIDE_X, y = SIDE_Y, w = SIDE_W, h = SIDE_H, sx = x + 10, sw = w - 20, tx = x + 68, tw = x + w - 10 - tx;
    Draw_Depth(DEPTH_PANEL);
    DrawPanel(GFX_TOP, x, y, w, h);
    Draw_Depth(DEPTH_ICON);
    Draw_IconScaled(GFX_TOP, x + 10, y + 10, 48, 6, Ui_StoreIcon(g_selected), 0, NULL, 0);
    Draw_Depth(DEPTH_PANEL);

    // Its name beside the picture (large if it fits), then what it costs.
    if (Draw_TextWidth(item->name, 2) <= tw)
        Draw_Text(GFX_TOP, tx, y + 11, 2, INK, item->name, 0);
    else
        Ui_DrawWrapped(GFX_TOP, tx, y + 8, tw, LINE_H + 4, INK, item->name, 2);
    const char *needs = Needs(g_selected);
    int py = y + 42;
    if (Store_Owned(g_selected))
        DrawBadge(GFX_TOP, tx, py, "Owned", OWNED);
    else if (needs != NULL)
        DrawBadge(GFX_TOP, tx, py, "Locked", OFF);
    else if (item->price == 0)
        Draw_Text(GFX_TOP, tx, py, 1, INK, "Free", 0);
    else
    {
        bool affordable = g_coins >= item->price;
        DrawCoin(GFX_TOP, tx, py + 2, affordable);
        snprintf(text, sizeof(text), "%d Play Coins", item->price);
        Draw_Text(GFX_TOP, tx + COIN_SIZE + COIN_GAP, py, 1, affordable ? INK : FAINT, text, 0);
    }

    // What unlocks it (a locked one), what it is, which item this is.
    int dy = y + 68;
    if (needs != NULL && !Store_Owned(g_selected))
        dy = Ui_DrawWrapped(GFX_TOP, sx, dy, sw, LINE_H + 4, ACCENT, needs, 2) + 4;
    Ui_DrawWrapped(GFX_TOP, sx, dy, sw, LINE_H + 4, SOFT, item->description, (y + h - 26 - dy) / (LINE_H + 4));
    snprintf(text, sizeof(text), "%d / %d", g_selected + 1, g_count);
    Draw_Text(GFX_TOP, x + w - 10 - Draw_TextWidth(text, 1), y + h - 20, 1, FAINT, text, 0);
}

// A magnifying glass with its top left at x, y.
static void DrawMagnifier(int x, int y, Color color)
{
    Draw_RoundRing(GFX_BOTTOM, x, y, 9, 9, 4, 2, color, 16);
    for (int k = 0; k < 3; k++)
        Draw_Rect(GFX_BOTTOM, x + 7 + k, y + 7 + k, 2, 2, color);
}

// The search field (white, like a panel) and the sort button (silver).
static void DrawLibraryTools(void)
{
    static const char *const SHORT[SORT_COUNT] = { "Recent", "Name", "Most done", "Least done", "Points" };
    char text[64], label[64];
    int  sort = API_FIELD(g_librarySort), show = API_FIELD(g_libraryShow);

    DrawPanel(GFX_BOTTOM, LIB_SEARCH_X, LIB_TOOL_Y, LIB_SEARCH_W, LIB_TOOL_H);
    DrawMagnifier(LIB_SEARCH_X + 7, LIB_TOOL_Y + 5, LIB_QUERY[0] != '\0' ? INK : SOFT);
    int right = LIB_SEARCH_X + LIB_SEARCH_W - 3, ty = LIB_TOOL_Y + (LIB_TOOL_H - LINE_H) / 2 - 1;
    if (LIB_QUERY[0] != '\0')
    {
        // An x that clears it (B), and how many games it found.
        int cx = right - 14;
        Draw_RoundRect(GFX_BOTTOM, cx, LIB_TOOL_Y + 3, 14, 14, 7, FAINT);
        for (int k = 0; k < 5; k++)
        {
            Draw_Rect(GFX_BOTTOM, cx + 4 + k, LIB_TOOL_Y + 7 + k, 1, 1, WHITE);
            Draw_Rect(GFX_BOTTOM, cx + 9 - k, LIB_TOOL_Y + 7 + k, 1, 1, WHITE);
        }
        snprintf(text, sizeof(text), "%d of %d", LIB_COUNT, g_gameCount);
        int countX = cx - 5 - Draw_TextWidth(text, 1);
        Draw_Text(GFX_BOTTOM, countX, ty, 1, SOFT, text, 0);
        Ui_Ellipsize(label, sizeof(label), LIB_QUERY, countX - 6 - (LIB_SEARCH_X + 22));
        Draw_Text(GFX_BOTTOM, LIB_SEARCH_X + 22, ty, 1, INK, label, 0);
    }
    else
    {
        snprintf(text, sizeof(text), "Search %d game%s", g_gameCount, g_gameCount == 1 ? "" : "s");
        Draw_Text(GFX_BOTTOM, LIB_SEARCH_X + 22, ty, 1, SOFT, text, 0);
        DrawGlyph(GFX_BOTTOM, right - 15, LIB_TOOL_Y + 2, "Y");
    }

    DrawButton(GFX_BOTTOM, LIB_SORT_X, LIB_TOOL_Y, LIB_SORT_W, LIB_TOOL_H, false);
    for (int k = 0; k < 3; k++)
        Draw_RoundRect(GFX_BOTTOM, LIB_SORT_X + 7, LIB_TOOL_Y + 6 + 4 * k, 10 - 3 * k, 2, 1, INK);
    // The order, and what's shown when that isn't every game (only that, when both don't fit).
    snprintf(text, sizeof(text), "%s", SHORT[sort]);
    if (show != SHOW_ALL)
    {
        snprintf(text, sizeof(text), "%s \xB7 %s", SHORT[sort], API_FIELD(Ui_ShowName)(show));
        if (Draw_TextWidth(text, 1) > LIB_SORT_W - 28)
            snprintf(text, sizeof(text), "%s", API_FIELD(Ui_ShowName)(show));
    }
    Ui_Ellipsize(label, sizeof(label), text, LIB_SORT_W - 28);
    Draw_Text(GFX_BOTTOM, LIB_SORT_X + 22, ty, 1, INK, label, 0);
}

// One game in the grid: a small silver button (the highlighted one in the favourite colour) with its
// icon (its initials when it has none), a bar of its achievements, a blue dot when they're all unlocked.
static void DrawLibraryGame(const Game *g, int x, int y, bool highlighted)
{
    const int ix = x + (LIB_CELL_W - LIB_ICON) / 2, iy = y + 5;
    DrawButton(GFX_BOTTOM, x, y, LIB_CELL_W, LIB_CELL_H, highlighted);
    if (g->hasIcon)
        Draw_IconScaled(GFX_BOTTOM, ix, iy, LIB_ICON, LIB_ICON / 8, g->icon, 0, NULL, 0);
    else
    {
        char initials[3] = { 0 };
        int  n = 0;
        for (const char *c = g->title; *c != '\0' && n < 2; c++)
        {
            bool start = c == g->title || c[-1] == ' ' || c[-1] == ':' || c[-1] == '-';
            if (start && ((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || (unsigned char)*c >= 0xC0))
                initials[n++] = *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c;
        }
        Draw_RoundRect(GFX_BOTTOM, ix, iy, LIB_ICON, LIB_ICON, LIB_ICON / 8, TRACK);
        Draw_Text(GFX_BOTTOM, ix + (LIB_ICON - Draw_TextWidth(initials, 1)) / 2, iy + (LIB_ICON - LINE_H) / 2, 1, SOFT, initials, 0);
    }
    DrawProgress(GFX_BOTTOM, x + 8, y + LIB_CELL_H - 10, LIB_CELL_W - 16, 4, g->unlocked, g->total);
    if (g->total > 0 && g->unlocked == g->total)
    {
        Draw_RoundRect(GFX_BOTTOM, x + LIB_CELL_W - 12, y + 3, 9, 9, 4, WHITE);
        Draw_RoundRect(GFX_BOTTOM, x + LIB_CELL_W - 10, y + 5, 5, 5, 2, ACCENT);
    }
}

// The sort and filter sheet: Sort by and Show, a button per line, the chosen ones with a filled
// circle, the highlighted line in the favourite colour.
static void DrawSortSheet(void)
{
    DrawTitle("Sort and filter", NULL);
    for (int column = 0; column < 2; column++)
    {
        int x = SORT_COL_X(column), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
        Draw_Text(GFX_BOTTOM, x + 4, STRIP_H + 3, 1, SOFT, column == 0 ? "Sort by" : "Show", 0);
        for (int k = 0; k < lines; k++)
        {
            int  y = SORT_TOP + k * SORT_PITCH, line = column == 0 ? k : SORT_COUNT + k;
            bool chosen = column == 0 ? k == API_FIELD(g_librarySort) : k == API_FIELD(g_libraryShow);
            DrawButton(GFX_BOTTOM, x, y, SORT_COL_W, SORT_LINE_H, line == API_FIELD(g_sortCursor));
            Draw_RoundRing(GFX_BOTTOM, x + 7, y + 6, 13, 13, 6, 2, chosen ? ACCENT : FAINT, 16);
            if (chosen)
                Draw_RoundRect(GFX_BOTTOM, x + 10, y + 9, 7, 7, 3, ACCENT);
            Draw_Text(GFX_BOTTOM, x + 26, y + (SORT_LINE_H - LINE_H) / 2 - 1, 1, INK,
                      column == 0 ? API_FIELD(Ui_SortName)(k) : API_FIELD(Ui_ShowName)(k), 0);
        }
    }
    DrawTabs();
}

static void DrawLibraryBottom(void)
{
    DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
    if (API_FIELD(g_sortOpen))
    {
        DrawSortSheet();
        return;
    }
    DrawTitle("Library", NULL);
    DrawLibraryTools();
    if (LIB_COUNT == 0)
    {
        DrawPanel(GFX_BOTTOM, 10, LIB_GRID_Y + 20, BOTTOM_WIDTH - 20, 60);
        CentredText(GFX_BOTTOM, LIB_GRID_Y + 32, 1, INK, "No games match.");
        CentredText(GFX_BOTTOM, LIB_GRID_Y + 52, 1, SOFT, LIB_QUERY[0] != '\0' ? "B clears the search." : "SELECT changes what's shown.");
    }
    for (int k = 0; k < LIB_COLS * LIB_ROWS; k++)
    {
        int i = LIB_TOP * LIB_COLS + k;
        if (i >= LIB_COUNT)
            break;
        DrawLibraryGame(&g_games[LIB_GAME(i)], LIB_GRID_X + (k % LIB_COLS) * LIB_PITCH_X,
                        LIB_GRID_Y + (k / LIB_COLS) * LIB_PITCH_Y, i == LIB_SELECTED);
    }
    if (LIB_COUNT > 0)
        DrawPage(LIB_SELECTED + 1, LIB_COUNT);
    DrawTabs();
}

// What's at x, y on the Library's bottom screen (a button's tap area reaches halfway into the gaps).
static int LibraryAt(int x, int y)
{
    if (API_FIELD(g_sortOpen))
    {
        for (int column = 0; column < 2; column++)
            for (int k = 0; k < (column == 0 ? SORT_COUNT : SHOW_COUNT); k++)
            {
                int left = SORT_COL_X(column), top = SORT_TOP + k * SORT_PITCH;
                if (x >= left - 4 && x < left + SORT_COL_W + 4 && y >= top - 2 && y < top + SORT_LINE_H + 3)
                    return column == 0 ? k : SORT_COUNT + k;
            }
        return LIBRARY_TAP_NONE;
    }
    if (y >= LIB_TOOL_Y - 2 && y < LIB_TOOL_Y + LIB_TOOL_H + 3)
        return x < LIB_SORT_X - 3 ? LIBRARY_TAP_SEARCH : LIBRARY_TAP_SORT;
    const int gap = (LIB_PITCH_X - LIB_CELL_W) / 2, gapY = (LIB_PITCH_Y - LIB_CELL_H) / 2;
    int c = (x - LIB_GRID_X + gap) / LIB_PITCH_X, r = (y - LIB_GRID_Y + gapY) / LIB_PITCH_Y;
    if (x < LIB_GRID_X - gap || y < LIB_GRID_Y - gapY || c >= LIB_COLS || r >= LIB_ROWS)
        return LIBRARY_TAP_NONE;
    int i = (LIB_TOP + r) * LIB_COLS + c;
    return i < LIB_COUNT ? i : LIBRARY_TAP_NONE;
}

static const ThemeSections SECTIONS_DS =
{
    .libraryColumns = LIB_COLS,
    .libraryRows = LIB_ROWS,
    .drawLibraryTop = DrawLibraryTop,
    .drawStoreTop = DrawStoreTop,
    .drawLibraryBottom = DrawLibraryBottom,
    .libraryAt = LibraryAt,
};

// ---- Popups: a dialog over the dimmed top screen, its title in a coloured bar

static void DrawDialogButton(int x, int y, int w, const char *button, const char *label)
{
    DrawButton(GFX_TOP, x, y, w, 26, false);
    int lw = Draw_TextWidth(label, 1), gw = Draw_TextWidth(button, 1) + 8 > 15 ? Draw_TextWidth(button, 1) + 8 : 15;
    int gx = x + (w - gw - 6 - lw) / 2;
    DrawGlyph(GFX_TOP, gx, y + 6, button);
    Draw_Text(GFX_TOP, gx + gw + 6, y + 6, 1, INK, label, 0);
}

static void DrawPopup(bool alone)
{
    PopupText t;
    char      code[32];

    Ui_PopupText(&t);
    Draw_Depth(0);
    if (alone)
    {
        DrawPaper(GFX_TOP, 0, SCREEN_HEIGHT);
        DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
    }
    else
        DrawPaper(GFX_TOP, STRIP_H + 1, FOOT_Y - 1);   // a bare page between the bars: nothing half-hidden behind it
    Draw_Darken(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, 0, 90);

    bool buttons = t.buttonA != NULL || t.buttonB != NULL;
    int  lines = t.lineCount + (t.showCode ? 1 : 0);
    const int w = 360, x = (TOP_WIDTH - w) / 2;
    int  h = 26 + 12 + 16 * lines + (t.progress ? 22 : 0) + (buttons ? 42 : 8) + 4;
    int  y = (SCREEN_HEIGHT - h) / 2;

    Draw_Depth(DEPTH_POPUP);
    DrawPanel(GFX_TOP, x, y, w, h);
    Draw_RoundRect(GFX_TOP, x + 1, y + 1, w - 2, 24, RADIUS - 1, t.problem ? BAD : ACCENT);
    Draw_Rect(GFX_TOP, x + 1, y + 13, w - 2, 12, t.problem ? BAD : ACCENT);
    TextIn(GFX_TOP, x, w, y + 6, 1, WHITE, t.title);

    int ly = y + 26 + 10;
    if (t.showCode)
    {
        snprintf(code, sizeof(code), "Error 0x%08lX", t.code);
        Draw_Text(GFX_TOP, x + 16, ly, 1, SOFT, code, 0);
        ly += 16;
    }
    for (int i = 0; i < t.lineCount; i++, ly += 16)
    {
        Color color = i == 0 && t.emphasizeFirst ? INK : t.centred ? INK : SOFT;
        if (t.centred)
            TextIn(GFX_TOP, x, w, ly, 1, color, t.lines[i]);
        else
            Draw_Text(GFX_TOP, x + 16, ly, 1, i == 0 ? INK : SOFT, t.lines[i], 0);
    }
    if (t.progress)
        DrawProgress(GFX_TOP, x + 24, ly + 6, w - 48, 8, t.done, t.total);

    const int bw = 130, by = y + h - 36;
    if (t.buttonA != NULL && t.buttonB != NULL)
    {
        DrawDialogButton(TOP_WIDTH / 2 - 8 - bw, by, bw, "B", t.buttonB);
        DrawDialogButton(TOP_WIDTH / 2 + 8, by, bw, "A", t.buttonA);
    }
    else if (t.buttonA != NULL)
        DrawDialogButton((TOP_WIDTH - bw) / 2, by, bw, "A", t.buttonA);
}

// ---- The share screen: the image framed on top, the QR code in a panel below

#define SHARE_SHOWN     180
#define QR_QUIET        4
#define QR_MOST         132

static void ScaleImage(const u8 *rgb, int from, u8 *out, int size)
{
    for (int y = 0; y < size; y++)
    {
        int sy = ((2 * y + 1) * from * 128) / size - 128;
        sy = sy < 0 ? 0 : sy;
        int y0 = sy >> 8, y1 = y0 + 1 < from ? y0 + 1 : y0, wy = sy & 255;
        for (int x = 0; x < size; x++, out += 3)
        {
            int sx = ((2 * x + 1) * from * 128) / size - 128;
            sx = sx < 0 ? 0 : sx;
            int x0 = sx >> 8, x1 = x0 + 1 < from ? x0 + 1 : x0, wx = sx & 255;
            const u8 *a = rgb + (y0 * from + x0) * 3, *b = rgb + (y0 * from + x1) * 3;
            const u8 *c = rgb + (y1 * from + x0) * 3, *d = rgb + (y1 * from + x1) * 3;
            for (int k = 0; k < 3; k++)
            {
                int top = a[k] * (256 - wx) + b[k] * wx, bottom = c[k] * (256 - wx) + d[k] * wx;
                out[k] = (u8)((top * (256 - wy) + bottom * wy) >> 16);
            }
        }
    }
}

static void DrawShareTop(void)
{
    static u8 shown[SHARE_SHOWN * SHARE_SHOWN * 3];
    ShareView v;
    Share_View(&v);
    ReadClock();
    Draw_Depth(0);
    DrawPaper(GFX_TOP, 0, SCREEN_HEIGHT);
    DrawStatus();
    const int x = (TOP_WIDTH - SHARE_SHOWN) / 2, y = STRIP_H + (SCREEN_HEIGHT - STRIP_H - SHARE_SHOWN) / 2;
    DrawPanel(GFX_TOP, x - 5, y - 5, SHARE_SHOWN + 10, SHARE_SHOWN + 10);
    ScaleImage(v.preview, SHARE_PREVIEW, shown, SHARE_SHOWN);
    Draw_Image(GFX_TOP, x, y, SHARE_SHOWN, SHARE_SHOWN, shown);
}

static void DrawShareBottom(void)
{
    ShareView v;
    Share_View(&v);
    Color tone = v.tone == SHARE_GOOD ? GOOD : v.tone == SHARE_BAD ? BAD : SOFT;
    const int width = BOTTOM_WIDTH - 40;

    DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
    DrawTitle("Share", NULL);
    switch (v.state)
    {
        case SHARE_OPENING:
            CentredText(GFX_BOTTOM, 100, 1, INK, "Making the image...");
            return;
        case SHARE_SERVING:
        {
            int total = v.qrSize + 2 * QR_QUIET;
            int module = QR_MOST / total > 4 ? 4 : QR_MOST / total;
            int box = total * module, x = (BOTTOM_WIDTH - box) / 2, y = STRIP_H + 6;
            DrawPanel(GFX_BOTTOM, x - 2, y - 2, box + 4, box + 4);
            for (int my = 0; my < v.qrSize; my++)
                for (int mx = 0; mx < v.qrSize; mx++)
                    if (Share_QrModule(mx, my))
                        Draw_Rect(GFX_BOTTOM, x + (QR_QUIET + mx) * module, y + (QR_QUIET + my) * module, module, module, QR_DARK);
            int ty = y + box + 6;
            CentredText(GFX_BOTTOM, ty, 1, INK, "Scan with a phone on the same Wi-Fi");
            CentredText(GFX_BOTTOM, ty + 16, 1, SOFT, v.url);
            if (v.status[0] != '\0')
                CentredText(GFX_BOTTOM, ty + 34, 1, tone, v.status);
            break;
        }
        case SHARE_MAKING:
            CentredText(GFX_BOTTOM, 90, 1, INK, "Getting the image ready...");
            if (v.status[0] != '\0')
                CentredText(GFX_BOTTOM, 114, 1, tone, v.status);
            break;
        case SHARE_NO_MEMORY:
            CentredText(GFX_BOTTOM, 40, 2, INK, "Couldn't make the image");
            CentredWrapped(GFX_BOTTOM, 84, width, 16, SOFT, "There wasn't enough memory for it.");
            DrawTabs();
            return;
        default:
        {
            bool failed = v.state == SHARE_SERVER_FAILED;
            CentredText(GFX_BOTTOM, 34, 2, INK, failed ? "Couldn't start sharing" : "No Wi-Fi connection");
            int y = CentredWrapped(GFX_BOTTOM, 76, width, 16, SOFT, failed ?
                                   "See /achievements/share.log for why." :
                                   "Connect the 3DS to Wi-Fi to send the image to your phone. It's sent from the 3DS "
                                   "itself, so the phone must be on the same network.");
            y = CentredWrapped(GFX_BOTTOM, y + 12, width, 16, INK, "Press A to save it to the SD card instead.");
            if (v.status[0] != '\0')
                CentredText(GFX_BOTTOM, y + 8, 1, tone, v.status);
            break;
        }
    }
    DrawTabs();
}

// ---- Settings: the highlighted one explained on top, a button for each below

static void DrawSettingsTop(int item)
{
    UiSetting set;
    Ui_Setting(item, &set);
    ReadClock();
    Draw_Depth(0);
    DrawPaper(GFX_TOP, 0, SCREEN_HEIGHT);
    DrawStatus();
    DrawFoot(false);
    const int x = 16, w = TOP_WIDTH - 32, h = FOOT_Y - 32 - 14;
    DrawPanel(GFX_TOP, x, 32, w, h);
    int tx;
    if (g_menu == MENU_THEMES && DrawPreviewIn(false, item, x, 32, h, &tx))
    {
        // A theme: its picture, its name, whether it's in use and what it is beside it.
        const int tw = x + w - 12 - tx;
        int ty = Ui_DrawWrappedScaled(GFX_TOP, tx, 46, tw, 2 * LINE_H, 2, INK, set.name, 2) + 6;
        if (set.value[0] != '\0')
        {
            DrawBadge(GFX_TOP, tx, ty, set.value, ACCENT);
            ty += 24;
        }
        Ui_DrawWrapped(GFX_TOP, tx, ty, tw, LINE_H + 4, SOFT, set.description, (32 + h - 10 - ty) / (LINE_H + 4));
        return;
    }
    Draw_Text(GFX_TOP, x + 14, 46, 2, INK, set.name, 0);
    int bw = Draw_TextWidth(set.value, 1) + 10;
    if (set.value[0] != '\0')
        DrawBadge(GFX_TOP, x + w - 14 - bw, 52, set.value, set.on ? ACCENT : FAINT);
    Ui_DrawWrapped(GFX_TOP, x + 14, 88, w - 28, LINE_H + 5, SOFT, set.description, 5);
}

static void DrawSettingsBottom(int item)
{
    DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
    const int count = Ui_MenuCount();
    // Scrolled in pixels where the app says so (theme API 14: a drag moves the buttons with the
    // stylus), else by whole lines; inside the list like the achievements.
    const int scroll = HasScrollPixels() ? API_FIELD(g_menuScrollPixels) : g_menuScroll * ITEM_PITCH;
    DrawTitle(Ui_MenuTitle(), NULL);
    Draw_ClipRows(STRIP_H + 1, LIST_TOP + LIST_ROWS * ITEM_PITCH);
    for (int i = scroll / ITEM_PITCH; i < count; i++)
    {
        UiSetting set;
        int y = LIST_TOP + i * ITEM_PITCH - scroll;
        if (y >= TAB_Y)
            break;
        Ui_Setting(i, &set);
        DrawButton(GFX_BOTTOM, ITEM_X, y, ITEM_W, ITEM_H, i == item);
        Draw_Text(GFX_BOTTOM, ITEM_X + 14, y + (ITEM_H - LINE_H) / 2, 1, INK, set.name, 0);
        int bw = Draw_TextWidth(set.value, 1) + 10;
        if (set.value[0] != '\0')
            DrawBadge(GFX_BOTTOM, ITEM_X + ITEM_W - 12 - bw, y + (ITEM_H - 15) / 2, set.value, set.on ? ACCENT : FAINT);
    }
    Draw_ClipRows(0, SCREEN_HEIGHT);
    if (count > LIST_ROWS)
        DrawPage(item + 1, count);
    DrawTabs();
}

// ---- The rest

static void DrawLoading(void)
{
    DrawPaper(GFX_TOP, 0, SCREEN_HEIGHT);
    DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
    CentredText(GFX_TOP, (SCREEN_HEIGHT - LINE_H) / 2, 1, INK, "Loading...");
}

// ---- In games (the tracker's banner and list, theme API 8: theme.h ThemeOverlay), laid out as the
// bottom screen here

#define DETAIL_X        10                              // an achievement in full: its white panel
#define DETAIL_W        (BOTTOM_WIDTH - 20)
#define DETAIL_H        (TAB_Y - 6 - LIST_TOP)

static OvColor Ov(Color c)
{
    return (OvColor){ c.r, c.g, c.b, 0 };
}

static void OvSetText(OvText *t, const char *format, int show, int align, int x, int y, Color color)
{
    snprintf(t->format, sizeof(t->format), "%s", format);
    t->show = (u8)show, t->align = (u8)align, t->font = OV_FONT_SMALL;
    t->x = (s16)x, t->y = (s16)y;
    t->color = t->complete = Ov(color);
}

// Each badge's fill (DrawBadge).
static Color BadgeFill(int style)
{
    switch (style)
    {
        case OV_BADGE_POINTS:
        case OV_BADGE_PROGRESS:
        case OV_BADGE_UNLOCKED:         return ACCENT;
        case OV_BADGE_MISSABLE:         return MISSABLE;
        default:                        return FAINT;
    }
}

static void OverlayLayoutDs(OverlayLayout *l)
{
    l->lineH[OV_FONT_SMALL] = LINE_H;
    l->lineH[OV_FONT_LARGE] = 2 * LINE_H;

    OvList *li = &l->list;
    li->top = LIST_TOP, li->pitch = ITEM_PITCH, li->height = ITEM_H, li->view = LIST_ROWS * ITEM_PITCH;
    li->clipTop = STRIP_H + 1, li->clipBottom = LIST_TOP + LIST_ROWS * ITEM_PITCH;
    li->iconX = ITEM_X + 8, li->iconY = (ITEM_H - ITEM_ICON) / 2, li->iconSize = ITEM_ICON;
    li->nameX = ITEM_TEXT_X, li->nameY = 5, li->nameGap = 8;
    li->badgeRight = ITEM_X + ITEM_W - 8, li->badgeY = 5, li->badgeGap = 4;
    li->descX = ITEM_TEXT_X, li->descY = 23, li->descWidth = ITEM_X + ITEM_W - 8 - ITEM_TEXT_X;
    li->descLineH = LINE_H, li->descLines = 1;
    li->emptyX = BOTTOM_WIDTH / 2, li->emptyY = 90, li->emptyAlign = OV_CENTRE;
    li->nameOn = Ov(INK), li->nameOff = Ov(SOFT), li->descOn = li->descOff = Ov(SOFT), li->empty = Ov(SOFT);
    snprintf(li->pointsFormat, sizeof(li->pointsFormat), "%%1 pts");
    OvSetText(&li->texts[0], "%1/%2", OV_SHOW_UNLOCKED, OV_RIGHT, BOTTOM_WIDTH - 8, 2, SOFT);
    OvSetText(&li->texts[1], "%1 / %2", OV_SHOW_POSITION, OV_CENTRE, BOTTOM_WIDTH / 2, PAGE_Y, SOFT);

    OvDetails *d = &l->details;
    const int bx = DETAIL_X + 10 + ICON_SIZE + 12;
    d->iconX = DETAIL_X + 10, d->iconY = LIST_TOP + 10;
    d->statusX = bx, d->statusY = LIST_TOP + 14, d->missableRight = 0, d->missableY = LIST_TOP + 14, d->badgeGap = 4;
    d->pointsX = bx, d->pointsY = LIST_TOP + 36;
    d->nameX = DETAIL_X + 10, d->nameY = LIST_TOP + 10 + ICON_SIZE + 10, d->nameWidth = DETAIL_W - 20;
    d->nameLineH = LINE_H + 4, d->nameLines = 3;
    d->descGap = 6, d->descLineH = LINE_H + 3, d->partLines = 3, d->partsGap = 6, d->bottom = TAB_Y - 12;
    d->nameOn = d->nameOff = Ov(INK), d->desc = Ov(SOFT), d->pointsOn = d->pointsOff = Ov(INK);
    d->partsHeading = Ov(INK), d->partDone = Ov(GOOD), d->partOpen = Ov(SOFT), d->measured = Ov(INK);
    snprintf(d->pointsFormat, sizeof(d->pointsFormat), "%%1 points");
    OvSetText(&d->texts[0], "%1 / %2", OV_SHOW_POSITION, OV_CENTRE, BOTTOM_WIDTH / 2, PAGE_Y, SOFT);

    l->blocked = (OvBlocked){ .iconY = 44, .titleY = 104, .textY = 126, .width = DETAIL_W - 40, .lineH = LINE_H + 3,
                              .gap = 6, .title = Ov(INK), .text = Ov(SOFT) };
    l->banner = (OvBanner){ .titleX = 14, .titleY = 2, .textX = 14, .textY = 14, .right = BOTTOM_WIDTH - 14, .gap = 6,
                            .title = Ov(ACCENT), .text = Ov(INK), .rightText = Ov(SOFT) };
    for (int s = 0; s < OV_BADGES; s++)
        l->badges[s] = (OvBadge){ .padLeft = 5, .padRight = 5, .textDy = 1, .text = Ov(WHITE) };
}

static void OverlayDrawDs(int piece, int arg, int x, int y, int w, int under)
{
    (void)under;
    switch (piece)
    {
        case OVERLAY_PIECE_LIST:
            DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
            DrawTitle("Achievements", NULL);
            DrawTabs();
            break;
        case OVERLAY_PIECE_DETAILS:
        case OVERLAY_PIECE_BLOCKED:
            DrawPaper(GFX_BOTTOM, 0, SCREEN_HEIGHT);
            DrawTitle(piece == OVERLAY_PIECE_DETAILS ? "Achievement" : "Achievements", NULL);
            DrawPanel(GFX_BOTTOM, DETAIL_X, LIST_TOP, DETAIL_W, DETAIL_H);
            DrawTabs();
            break;
        case OVERLAY_PIECE_ROW:
            DrawButton(GFX_BOTTOM, ITEM_X, y, ITEM_W, ITEM_H, arg != 0);
            break;
        case OVERLAY_PIECE_BADGE:
            Draw_RoundRect(GFX_BOTTOM, x, y, w, 15, 4, BadgeFill(arg));
            break;
        case OVERLAY_PIECE_BANNER:      // a silver button across the top
            DrawButton(GFX_BOTTOM, 4, 1, BOTTOM_WIDTH - 8, OVERLAY_BANNER_H - 4, false);
            break;
    }
}

static const ThemeOverlay OVERLAY_DS = { OverlayLayoutDs, OverlayDrawDs };

static void Reset(void)
{
    TellApp();
    if (HasOverlay())
        API_FIELD(Theme_SetOverlay)(&THEME_DS, &OVERLAY_DS);
    if (HasSections())
        API_FIELD(Theme_SetSections)(&THEME_DS, &SECTIONS_DS);
}

static bool Animate(int selected, int ms)
{
    (void)selected;
    (void)ms;
    return false;
}

static bool TopCovers(int heroLevel)
{
    (void)heroLevel;
    return true;
}

// The clock moved on a minute, or the battery changed.
static bool TopChanged(void)
{
    bool charging;
    int  battery = Ui_Battery(&charging);
    return time(NULL) / 60 != s_clockMinute || battery != s_battery || charging != s_charging;
}

const Theme THEME_DS =
{
    .id = "ds",
    .name = "DS",
    .description = "In the style of the original DS menu: graph paper, silver buttons and a clock.",
    .font = DRAW_FONT_SYSTEM,
    .listTop = LIST_TOP,
    .listHeight = LIST_ROWS * ITEM_PITCH,
    .boxHeight = ITEM_PITCH,
    .tabWidth = TAB_W + 4,
    .tabTop = TAB_Y,
    .minPositions = 1,
    .gameList = true,
    .pickColumns = 2,
    .fadeTop = PAPER_RGB,
    .fadeBottom = PAPER_RGB,
    .drawLoading = DrawLoading,
    .reset = Reset,
    .animate = Animate,
    .topCovers = TopCovers,
    .drawTopBackground = NULL,
    .drawTop = DrawTop,
    .drawPopup = DrawPopup,
    .drawBottom = DrawBottom,
    .drawIdle = NULL,
    .topChanged = TopChanged,
    .drawShareTop = DrawShareTop,
    .drawShareBottom = DrawShareBottom,
    .drawSettingsTop = DrawSettingsTop,
    .drawSettingsBottom = DrawSettingsBottom,
};

THEME_MODULE_DEFINE(THEME_DS, "ds", "DS", "In the style of the original DS menu: graph paper, silver buttons and a clock.")
