// The "modern" theme: dark screens. Top: a row of the games' icons, the selected one largest
// on the left in a gold frame with a light running around it, over the game's art; a tile for
// every game last (it opens the Library). Bottom: the selected game's progress bar and
// achievements, one box each (trophy, name, description, points; gold trophy, green name =
// unlocked), or what the store sells. Home, Library and Store on a pill in the status bar (L/R);
// the Library is a grid of every game with a search and sort bar.
#include "theme.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "bench.h"
#include "share.h"
#include "share_image.h"
#include "ui.h"
#include "update.h"

// Colours, as in the tracker's menu and banner.
static const Color ACCENT = { 255, 209, 102 };       // the logo's yellow
static const Color HINT = { 255, 209, 102 };
static const Color WHITE = { 255, 255, 255 };
static const Color BLACK = { 0, 0, 0 };
static const Color GREEN = { 50, 205, 50 };         // LimeGreen, unlocked
static const Color GOLD = { 255, 196, 40 };
static const Color GREY = { 140, 140, 150 };
static const Color LIGHT = { 205, 205, 212 };       // longer text, easier to read than GREY
static const Color DARK = { 50, 50, 58 };
static const Color SCROLLBAR = { 110, 110, 120 };
static const Color RED = { 235, 70, 70 };
static const Color MISSABLE = { 255, 128, 64 };     // an achievement that can be missed for good
static const Color SHINE = { 255, 255, 245 };       // the light running around the selected game's frame
static const Color PILL = { 22, 22, 28 };           // behind each button hint
static const Color COIN_RIM = { 232, 168, 24 };     // a Play Coin next to a number, as on the store's bag
static const Color COIN_FACE = { 255, 222, 120 };
#define BG_TOP_RGB      { 12, 12, 16 }  // the bottom screen: a faint fade from this
#define BG_BOTTOM_RGB   { 24, 24, 31 }  // to this
static const Color BG_TOP = BG_TOP_RGB;
static const Color BG_BOTTOM = BG_BOTTOM_RGB;
static const Color KEY = { 70, 70, 82 };            // an L or R key on the sections' pill, the Y on the search bar
static const Color FIELD = { 36, 36, 44 };          // the Library's search field and sort button
static const Color ALL_TILE = { 30, 30, 38 };       // Home's tile for every game
static const Color ALL_SQUARE = { 150, 150, 165 };

#define MARGIN          8

// Top screen: a row of game tiles across the middle, hints at the bottom.
#define TILE_LEFT       16
#define TILE_GAP        4
#define TILE_MIDDLE     120             // the row is centred on this y
#define ROW_POSITIONS   5               // positions to scroll through, even with fewer games
#define TILE_RADIUS(s)  ((s) / 8)       // corner radius of a tile of size s
#define TILE_BIG        112
#define TILE_SMALL      60
#define TILE_GROW_MS    160             // a tile changing between the two sizes
#define CAMERA_EASE_MS  70              // lower = the row catches up faster
#define NAME_Y          (TILE_MIDDLE + TILE_BIG / 2 + 8)    // the selected game's name
#define PILL_H          21                                  // the button hints along the bottom,
#define PILL_PAD        10                                  // each in a dark pill
#define PILL_GAP        6
#define PILL_Y          (SCREEN_HEIGHT - PILL_H - 4)
#define STATUS_Y        4                                   // the status bar's pills along the top
#define STATUS_EDGE     2                                   // ... right up to the screen's sides (room between them)
#define STATUS_PAD      7                                   // ... a little tighter inside than the hints
#define TILE_DIM        90              // how much darker (of 256) the tiles that aren't selected are
#define SHADOW_BLUR     10              // the selected tile's shadow: how far it fades out,
#define SHADOW_DROP     4               // how much lower than the tile it is,
#define SHADOW_STRENGTH 150             // and how dark (of 256) right under it
#define SLOT_ALPHA      5               // an empty slot's outline (of 16)

// 3D (top screen, with the slider up): how far each layer is in front of the screen (positive)
// or behind it, as the gap between the eyes' images at full slider, in pixels. The other tiles,
// the selected tile's shadow and the hints sit on the screen (0).
#define DEPTH_HERO      -10             // the game's background, behind the screen
_Static_assert(DEPTH_HERO >= -HERO_MARGIN && DEPTH_HERO <= HERO_MARGIN, "hero.bin's margins must cover the background's move");
#define DEPTH_SELECTED  6               // the selected tile, its frame and name come forward
#define DEPTH_POPUP     8               // popups in front of everything

// Bottom screen: the opened game's unlock count and progress bar, then one box
// per achievement.
#define PROGRESS_H      20
#define BOX_H           55
#define BOX_ROWS        (LIST_H / BOX_H)
#define BOX_LEFT        10                          // right of the scrollbar
#define BOX_ICON_X      (BOX_LEFT + 4)
#define BOX_TEXT_X      (BOX_ICON_X + ICON_SIZE + 8)
#define BOX_TEXT_W      (BOTTOM_WIDTH - MARGIN - BOX_TEXT_X)
#define PROMPTS_TOP     212                                         // the button prompts' strip (and tap areas),
#define PROMPT_W        112                                         // this wide from each side
#define LIST_H          (PROMPTS_TOP - PROGRESS_H)                  // the boxes' part of the screen, above the prompts
#define SELECT_X        (BOX_LEFT - 2)                              // the selected box's outline
#define SELECT_W        (BOTTOM_WIDTH - 4 - SELECT_X)
#define SELECT_LINE     2
#define SELECT_RADIUS   8
#define BAR_H           6                                           // the progress bar, rounded
#define SCROLL_W        4                                           // the scrollbar, rounded
#define COIN_SIZE       11                                          // a coin before a number of Play Coins
#define COIN_GAP        4

// The share screen's QR code.
#define QR_QUIET        4               // light modules around the code, as the standard asks
#define QR_HEIGHT       170             // most pixels the code (with its margin) may take

// Bottom screen, one achievement in full (A).
#define DETAIL_MARGIN   10
#define DETAIL_NAME_LINE (LINE_H + 4)                              // the name, the same size as in the game's list
#define DETAIL_LINE     (LINE_H + 3)
#define DETAIL_PART_LINES 3                                         // a description's lines above its parts
#define PROMPT_Y        (SCREEN_HEIGHT - 16)                        // the button prompts in the bottom corners

// The row: how far each position is from small (0) to big (256), and how far the row
// has scrolled, in 1/16ths of a pixel.
static int s_tileScale[MAX_GAMES + ROW_POSITIONS];
static int s_camera;

// A rounded bar, like the share image's: gold when everything is unlocked, else green.
static void DrawProgressBar(gfxScreen_t screen, int x, int y, int w, int h, int unlocked, int total)
{
    Draw_RoundRect(screen, x, y, w, h, h / 2, DARK);
    if (total > 0 && unlocked > 0)
    {
        int fill = w * unlocked / total;
        if (fill < h)
            fill = h;               // a rounded bar needs at least its height
        Draw_RoundRect(screen, x, y, fill, h, h / 2, unlocked == total ? GOLD : GREEN);
    }
}

static void DrawScrollbar(gfxScreen_t screen, int x, int top, int track, int visible, int scroll, int count)
{
    if (count <= visible)
        return;
    int thumb = track * visible / count;
    if (thumb < 12)
        thumb = 12;
    int y = top + (track - thumb) * scroll / (count - visible);
    Draw_RoundRect(screen, x, y, SCROLL_W, thumb, SCROLL_W / 2, SCROLLBAR);
}

// A game's icon, or its title in a grey box when it isn't installed, darkened by dim (0-256),
// and in a frame (DRAW_FRAME pixels around it) when frame isn't NULL. While it's moving
// (changing size), it's drawn quickly from its largest image.
static void DrawTile(const Game *g, int x, int y, int size, int dim, const Color *frame, bool moving)
{
    int radius = TILE_RADIUS(size);
    int inset = radius / 2 > 4 ? radius / 2 : 4;    // keeps the title inside the rounded corners

    if (g->hasIcon)
    {
        Draw_IconScaled(GFX_TOP, x, y, size, radius, g->icon, dim, frame, moving ? TILE_BIG : 0);
        return;
    }
    if (frame != NULL)
        Draw_RoundRect(GFX_TOP, x - DRAW_FRAME, y - DRAW_FRAME, size + 2 * DRAW_FRAME, size + 2 * DRAW_FRAME,
                       radius + DRAW_FRAME, *frame);
    Draw_RoundRect(GFX_TOP, x, y, size, size, radius, DARK);
    Ui_DrawWrapped(GFX_TOP, x + inset, y + inset, size - 2 * inset, LINE_H + 4, WHITE, g->title, (size - 2 * inset) / (LINE_H + 4));
    Draw_Darken(GFX_TOP, x, y, size, size, radius, dim);
}

// Positions to scroll through: every game, empty squares up to ROW_POSITIONS, then the store.
static int RowPositions(void)
{
    return Ui_RowPositions();
}

// A Play Coin before a number, its top at y.
static void DrawCoin(gfxScreen_t screen, int x, int y, bool bright)
{
    Draw_RoundRect(screen, x, y, COIN_SIZE, COIN_SIZE, COIN_SIZE / 2, bright ? COIN_RIM : GREY);
    Draw_RoundRect(screen, x + 2, y + 2, COIN_SIZE - 4, COIN_SIZE - 4, (COIN_SIZE - 4) / 2, bright ? COIN_FACE : LIGHT);
}

static int TileSize(int position)
{
    return TILE_SMALL + (TILE_BIG - TILE_SMALL) * s_tileScale[position] / 256;
}

static void TellOverlay(void);

static void Reset(void)
{
    memset(s_tileScale, 0, sizeof(s_tileScale));
    s_tileScale[0] = 256;
    s_camera = 0;
    TellOverlay();
}

// Eases the tile sizes and the row's scroll toward the selection. True while still moving.
static bool AnimateRow(int selected, int milliseconds)
{
    static int cameraTarget;
    bool moving = false;
    if (Ui_Sections() && g_section != SECTION_HOME)
        return false;                   // the row stays as it was until Home shows again
    int  step = milliseconds * 256 / TILE_GROW_MS;

    if (step < 1)
        step = 1;
    for (int i = 0; i < RowPositions(); i++)
    {
        int target = i == selected ? 256 : 0;
        if (s_tileScale[i] != target)
        {
            s_tileScale[i] = Ui_Approach(s_tileScale[i], target, step);
            moving = true;
        }
    }

    // The row only scrolls when the selection would leave the screen, measured with
    // the tiles at their final sizes.
    int left = selected * (TILE_SMALL + TILE_GAP);
    int right = left + TILE_BIG;
    if (left < cameraTarget)
        cameraTarget = left;
    if (right - cameraTarget > TOP_WIDTH - 2 * TILE_LEFT)
        cameraTarget = right - (TOP_WIDTH - 2 * TILE_LEFT);

    int difference = cameraTarget * 16 - s_camera;
    if (difference != 0)
    {
        int move = difference * milliseconds / CAMERA_EASE_MS;
        if (move == 0)
            move = difference > 0 ? 1 : -1;
        s_camera = Ui_Approach(s_camera, cameraTarget * 16, move > 0 ? move : -move);
        moving = true;
    }
    return moving;
}

// A dark pill with something on it, kept (Draw_StampKeep) so the same thing at the same place is
// drawn again in one copy. PillAgain: true if it was; else it draws the empty pill to draw on,
// then PillKeep keeps it.
typedef struct
{
    DrawStamp   stamp;
    char        key[48];            // what it showed
} Pill;

static bool PillAgain(Pill *p, const char *key, int x, int y, int w)
{
    if (p->stamp.kept && p->stamp.x == x && p->stamp.y == y && p->stamp.w == w && strcmp(p->key, key) == 0 &&
        Draw_StampAgain(&p->stamp))
        return true;
    Draw_RoundRect(GFX_TOP, x, y, w, PILL_H, PILL_H / 2, PILL);
    return false;
}

static void PillKeep(Pill *p, const char *key, int x, int y, int w)
{
    Draw_StampKeep(&p->stamp, GFX_TOP, x, y, w, PILL_H, PILL_H / 2, PILL);
    snprintf(p->key, sizeof(p->key), "%s", key);
}

// The top screen's last line: each button hint in its own dark pill from the left ("Y: Share"
// only when a game is selected; START still exits, with no hint), the app's version at the right.
static void DrawHints(bool canShare)
{
    static const char settings[] = "X: Settings", share[] = "Y: Share";
    static Pill pills[3];
    char version[24];
    int  w = Draw_TextWidth(settings, 1) + 2 * PILL_PAD, x = MARGIN;

    if (!PillAgain(&pills[0], settings, x, PILL_Y, w))
    {
        Draw_TextShadow(GFX_TOP, x + PILL_PAD, PILL_Y + 4, 1, HINT, settings, 0);
        PillKeep(&pills[0], settings, x, PILL_Y, w);
    }
    if (canShare)
    {
        x += w + PILL_GAP;
        w = Draw_TextWidth(share, 1) + 2 * PILL_PAD;
        if (!PillAgain(&pills[1], share, x, PILL_Y, w))
        {
            Draw_TextShadow(GFX_TOP, x + PILL_PAD, PILL_Y + 4, 1, HINT, share, 0);
            PillKeep(&pills[1], share, x, PILL_Y, w);
        }
    }

    snprintf(version, sizeof(version), "Ver. %s", Update_AppVersion());
    w = Draw_TextWidth(version, 1) + 2 * PILL_PAD, x = TOP_WIDTH - MARGIN - w;
    if (!PillAgain(&pills[2], version, x, PILL_Y, w))
    {
        Draw_TextShadow(GFX_TOP, x + PILL_PAD, PILL_Y + 4, 1, LIGHT, version, 0);
        PillKeep(&pills[2], version, x, PILL_Y, w);
    }
}

// ---- The status bar along the top, as in the 3DS theme: the tracker at the left, the date, time
// and battery at the right, each in a pill like the hints.

static int    s_battery = -1;       // 0-5, or -1 if it can't be read
static bool   s_charging;
static time_t s_clockMinute;        // the minute the clock last showed

// Home Library Store on a pill between the status bar's two, centred in the gap: the one shown
// gold and underlined, the L and R keys that switch them at the ends.
#define SECTION_GAP     8
#define SECTION_PAD     5
#define SECTION_KEY_W   12
static void DrawSections(int left, int right)
{
    static Pill pill;
    char key[8];
    int  textW = 0;
    for (int i = 0; i < SECTION_COUNT; i++)
        textW += Draw_TextWidth(Ui_SectionName(i), 1);
    int w = 2 * (SECTION_PAD + SECTION_KEY_W + SECTION_PAD) + textW + (SECTION_COUNT - 1) * SECTION_GAP;
    int x = (left + right - w) / 2;
    snprintf(key, sizeof(key), "tabs %d", g_section);
    if (PillAgain(&pill, key, x, STATUS_Y, w))
        return;
    for (int k = 0; k < 2; k++)
    {
        int kx = k == 0 ? x + SECTION_PAD : x + w - SECTION_PAD - SECTION_KEY_W;
        const char *letter = k == 0 ? "L" : "R";
        Draw_RoundRect(GFX_TOP, kx, STATUS_Y + 4, SECTION_KEY_W, PILL_H - 8, 3, KEY);
        Draw_Text(GFX_TOP, kx + (SECTION_KEY_W - Draw_TextWidth(letter, 1)) / 2, STATUS_Y + 5, 1, WHITE, letter, 0);
    }
    int tx = x + SECTION_PAD + SECTION_KEY_W + SECTION_PAD;
    for (int i = 0; i < SECTION_COUNT; i++)
    {
        const char *name = Ui_SectionName(i);
        int tw = Draw_TextWidth(name, 1);
        Draw_Text(GFX_TOP, tx, STATUS_Y + 3, 1, i == g_section ? ACCENT : GREY, name, 0);
        if (i == g_section)
            Draw_RoundRect(GFX_TOP, tx, STATUS_Y + PILL_H - 4, tw, 2, 1, ACCENT);
        tx += tw + SECTION_GAP;
    }
    PillKeep(&pill, key, x, STATUS_Y, w);
}

static void DrawStatusBar(void)
{
    static Pill tracker, clock;
    char text[32], key[48];

    const char *label = g_trackerRunning ? "Tracker on" : "Tracker off";
    int w = STATUS_PAD + 7 + 6 + Draw_TextWidth(label, 1) + STATUS_PAD, x = STATUS_EDGE;
    if (!PillAgain(&tracker, label, x, STATUS_Y, w))
    {
        Draw_RoundRect(GFX_TOP, x + STATUS_PAD, STATUS_Y + 7, 7, 7, 3, g_trackerRunning ? GREEN : GREY);
        Draw_TextShadow(GFX_TOP, x + STATUS_PAD + 13, STATUS_Y + 4, 1, WHITE, label, 0);
        PillKeep(&tracker, label, x, STATUS_Y, w);
    }
    int trackerEnd = x + w;

    // Date and time as the 3DS writes them (its clock is already local time), and the battery:
    // an outline filled in fifths, green while charging.
    time_t now = time(NULL);
    // (Without the weekday when the sections need the room.)
    strftime(text, sizeof(text), Ui_Sections() ? "%m/%d %H:%M" : "%m/%d (%a) %H:%M", gmtime(&now));
    s_clockMinute = now / 60;
    s_battery = Ui_Battery(&s_charging);
    snprintf(key, sizeof(key), "%s %d %d", text, s_battery, s_charging);
    int tw = Draw_TextWidth(text, 1);
    w = STATUS_PAD + tw + 5 + 22 + STATUS_PAD, x = TOP_WIDTH - STATUS_EDGE - w;
    if (!PillAgain(&clock, key, x, STATUS_Y, w))
    {
        Draw_TextShadow(GFX_TOP, x + STATUS_PAD, STATUS_Y + 4, 1, WHITE, text, 0);
        int bx = x + STATUS_PAD + tw + 5, by = STATUS_Y + 5;
        Draw_RoundRect(GFX_TOP, bx, by, 20, 11, 2, LIGHT);
        Draw_Rect(GFX_TOP, bx + 20, by + 3, 2, 5, LIGHT);
        Draw_Rect(GFX_TOP, bx + 1, by + 1, 18, 9, PILL);
        if (s_battery > 0)
            Draw_Rect(GFX_TOP, bx + 2, by + 2, 16 * s_battery / 5, 7, s_charging ? GREEN : WHITE);
        PillKeep(&clock, key, x, STATUS_Y, w);
    }
    if (Ui_Sections())
        DrawSections(trackerEnd, x);
}

// The clock moved on a minute, or the battery changed.
static bool TopChanged(void)
{
    bool charging;
    int  battery = Ui_Battery(&charging);
    return time(NULL) / 60 != s_clockMinute || battery != s_battery || charging != s_charging;
}

// How far forward tile i comes in 3D: the selected one fully, easing along with its size.
static int TileDepth(int i)
{
    return DEPTH_SELECTED * s_tileScale[i] / 256;
}

// The row's games: positions 0..this-1 (Home's most recently played, or every game).
static int RowGames(void)
{
    return Ui_Sections() ? Ui_HomeGames() : g_gameCount;
}

// Home's last position: every game, in the Library. A dark tile with a grid of squares and
// "All 50" under it, dimmed by dim, in a gold frame when selected.
static void DrawAllTile(int x, int y, int size, int dim, bool selected)
{
    char text[16];
    int  radius = TILE_RADIUS(size);
    if (selected)
        Draw_RoundRect(GFX_TOP, x - DRAW_FRAME, y - DRAW_FRAME, size + 2 * DRAW_FRAME, size + 2 * DRAW_FRAME,
                       radius + DRAW_FRAME, ACCENT);
    Draw_RoundRect(GFX_TOP, x, y, size, size, radius, ALL_TILE);
    int cell = size * 7 / 60, step = size * 9 / 60, gx = x + (size - (2 * step + cell)) / 2, gy = y + size * 12 / 60;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            Draw_RoundRect(GFX_TOP, gx + c * step, gy + r * step, cell, cell, cell / 4 > 1 ? cell / 4 : 1, ALL_SQUARE);
    // The label grows and shrinks with the tile: scale 2 when it's selected (TILE_BIG).
    snprintf(text, sizeof(text), "All %d", g_gameCount);
    int zoom = 256 * size / TILE_BIG;
    Draw_TextZoom(GFX_TOP, x + (size - Draw_TextZoomWidth(text, zoom)) / 2, y + size - 32 * size / TILE_BIG, zoom, LIGHT, text);
    Draw_Darken(GFX_TOP, x, y, size, size, radius, dim);
}

static void DrawThemeListTop(int heroLevel);
static bool ThemeListShown(void);

static void DrawTop(int selected, int heroLevel)
{
    if (ThemeListShown())
    {
        DrawThemeListTop(heroLevel);    // (the settings' theme list: its picture)
        return;
    }
    Draw_Depth(0);
    BENCH_TIME(BENCH_HINTS, DrawHints(selected < RowGames()));
    DrawStatusBar();

    if (g_gameCount == 0)
    {
        Draw_TextShadow(GFX_TOP, MARGIN, STATUS_Y + PILL_H + 8, 1, WHITE, "No games with achievements found.", 0);
        Draw_TextShadow(GFX_TOP, MARGIN, STATUS_Y + PILL_H + 24, 1, GREY, "Definitions go in /achievements/<TitleID>/definitions.txt", 0);
        return;
    }

    // Where the selected tile is, so its shadow goes down before any tile.
    int x = TILE_LEFT - s_camera / 16;
    int selectedX = x, selectedY = 0, selectedSize = 0;
    for (int i = 0; i < RowPositions() && x < TOP_WIDTH; i++)
    {
        int size = TileSize(i);
        if (i == selected)
            selectedX = x, selectedY = TILE_MIDDLE - size / 2, selectedSize = size;
        x += size + TILE_GAP;
    }
    // A game's (or the store's) tile and frame are solid over it; an empty slot's outline isn't.
    if (selectedSize > 0)
        BENCH_TIME(BENCH_SHADOW, Draw_Shadow(GFX_TOP, selectedX - 2, selectedY - 2, selectedSize + 4, selectedSize + 4,
                                             TILE_RADIUS(selectedSize) + 2, SHADOW_BLUR, SHADOW_DROP, SHADOW_STRENGTH,
                                             selected < RowGames() || Ui_IsStore(selected) || Ui_IsAll(selected)
                                                 ? TileDepth(selected) : DRAW_UNCOVERED));

    // The tiles: the others a little darker, so the selected one stands out. Slots past the
    // last game are faint outlines.
    x = TILE_LEFT - s_camera / 16;
#ifdef BENCH
    u64 tilesStart = svcGetSystemTick();
#endif
    for (int i = 0; i < RowPositions() && x < TOP_WIDTH; i++)
    {
        int size = TileSize(i), radius = TILE_RADIUS(size);
        int y = TILE_MIDDLE - size / 2;

        if (x + size + 2 > 0)
        {
            Draw_Depth(TileDepth(i));
            if (Ui_IsAll(i))
                DrawAllTile(x, y, size, TILE_DIM * (256 - s_tileScale[i]) / 256, i == selected);
            else if (i < RowGames() || Ui_IsStore(i))
            {
                // Dimmed as it shrinks away from being selected, so the change eases. The
                // selected one is in a gold frame. The store's tile is last.
                bool moving = s_tileScale[i] != 0 && s_tileScale[i] != 256;   // growing or shrinking
                DrawTile(i < RowGames() ? &g_games[i] : &g_storeTile, x, y, size, TILE_DIM * (256 - s_tileScale[i]) / 256,
                         i == selected ? &ACCENT : NULL, moving);
            }
            else
            {
                if (i == selected)
                    Draw_RoundRing(GFX_TOP, x - 2, y - 2, size + 4, size + 4, radius + 2, 2, ACCENT, 16);
                Draw_RoundRing(GFX_TOP, x, y, size, size, radius, 2, WHITE, SLOT_ALPHA);
            }
        }
        x += size + TILE_GAP;
    }
#ifdef BENCH
    Bench_Add(BENCH_TILES, svcGetSystemTick() - tilesStart);
#endif

    // The light running around the selected frame, once the tiles next to it are drawn (its
    // glow reaches toward them). It and the name are as far forward as the tile.
    Draw_Depth(selected < RowPositions() ? TileDepth(selected) : 0);
    if (selectedSize > 0)
        BENCH_TIME(BENCH_LIGHT, Draw_FrameShine(GFX_TOP, selectedX - 2, selectedY - 2, selectedSize + 4, selectedSize + 4,
                                                TILE_RADIUS(selectedSize) + 2, 2, ACCENT, SHINE));

    // The selected game's name under its tile, kept on the screen.
    if (selected < RowGames() || Ui_IsAll(selected))
    {
        char name[72];
        Ui_Ellipsize(name, sizeof(name), Ui_IsAll(selected) ? "All games" : g_games[selected].title,
                     TOP_WIDTH - TILE_LEFT - MARGIN);
        int nameX = selectedX;
        if (nameX + Draw_TextWidth(name, 1) > TOP_WIDTH - MARGIN)
            nameX = TOP_WIDTH - MARGIN - Draw_TextWidth(name, 1);
        if (nameX < TILE_LEFT)
            nameX = TILE_LEFT;
        Draw_TextShadow(GFX_TOP, nameX, NAME_Y, 1, WHITE, name, 0);
    }
    else if (Ui_IsStore(selected))
    {
        // "Store", then the Play Coins there are to spend.
        char coins[32];
        int  storeW = Draw_TextWidth("Store", 1), width = storeW;
        snprintf(coins, sizeof(coins), "%d Play Coins", g_coins);
        if (g_coins >= 0)
            width += 12 + COIN_SIZE + COIN_GAP + Draw_TextWidth(coins, 1);
        int nameX = selectedX;
        if (nameX + width > TOP_WIDTH - MARGIN)
            nameX = TOP_WIDTH - MARGIN - width;
        if (nameX < TILE_LEFT)
            nameX = TILE_LEFT;
        Draw_TextShadow(GFX_TOP, nameX, NAME_Y, 1, WHITE, "Store", 0);
        if (g_coins >= 0)
        {
            nameX += storeW + 12;
            DrawCoin(GFX_TOP, nameX, NAME_Y + 1, true);
            Draw_TextShadow(GFX_TOP, nameX + COIN_SIZE + COIN_GAP, NAME_Y, 1, GOLD, coins, 0);
        }
    }
}

// The button prompts (g_tabs) in the bottom corners, "B: Back" style, yellow; white while touched.
static void DrawPrompts(void)
{
    for (int side = TAB_LEFT; side <= TAB_RIGHT; side++)
    {
        const UiTab *t = &g_tabs[side];
        if (t->key == 0)
            continue;
        char text[32];
        snprintf(text, sizeof(text), "%s: %s", t->button, t->label);
        int x = side == TAB_LEFT ? MARGIN : BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1);
        Draw_Text(GFX_BOTTOM, x, PROMPT_Y, 1, g_tabPressed == side ? WHITE : HINT, text, 0);
    }
}

// One achievement's box: trophy | name, "Missable" while it's locked and can be missed, "3/6"
// while it's locked and done in parts, points / description. The selected one has a white outline.
static void DrawBox(int i, int y)
{
    char text[24];
    bool unlocked = g_unlocked[i];

    if (i == g_selected)
        Draw_RoundRing(GFX_BOTTOM, SELECT_X, y, SELECT_W, BOX_H, SELECT_RADIUS, SELECT_LINE, WHITE, 16);

    Draw_TrophyIcon(GFX_BOTTOM, BOX_ICON_X, y + (BOX_H - ICON_SIZE) / 2, Ui_AchievementIcon(i, unlocked));

    snprintf(text, sizeof(text), "%u pts", g_points[i]);
    int pointsX = BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1);
    Draw_Text(GFX_BOTTOM, pointsX, y + 6, 1, unlocked ? GOLD : GREY, text, 0);
    int nameEnd = pointsX;
    bool progress = g_partsTotal[i] > 0 && !unlocked;
    if (progress)
        snprintf(text, sizeof(text), "%u/%u", g_partsDone[i], g_partsTotal[i]);
    else                                        // measured progress, e.g. "4,200/5,000" coins
        progress = Ui_Measured(i, false, text, sizeof(text));
    if (progress)
    {
        nameEnd -= Draw_TextWidth(text, 1) + 8;
        Draw_Text(GFX_BOTTOM, nameEnd, y + 6, 1, GOLD, text, 0);
    }
    if (g_missable[i] && !unlocked)
    {
        nameEnd -= Draw_TextWidth("Missable", 1) + 8;
        Draw_Text(GFX_BOTTOM, nameEnd, y + 6, 1, MISSABLE, "Missable", 0);
    }

    char name[80];
    Ui_Ellipsize(name, sizeof(name), g_names[i], nameEnd - 6 - BOX_TEXT_X);
    Draw_Text(GFX_BOTTOM, BOX_TEXT_X, y + 6, 1, unlocked ? GREEN : WHITE, name, 0);

    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    Ui_DrawWrapped(GFX_BOTTOM, BOX_TEXT_X, y + 24, BOX_TEXT_W, LINE_H + 2, GREY, description, 2);
}

// scroll is in pixels, so a drag can stop between two boxes.
static void DrawBoxes(const Game *g, int scroll, bool loaded)
{
    char text[32];

    // A faint fade behind the list. The boxes first: the one scrolling off the top slides
    // under the header.
    Draw_Gradient(GFX_BOTTOM, PROGRESS_H, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    int first = scroll / BOX_H;
    int y = PROGRESS_H - scroll % BOX_H;
    Draw_ClipRows(PROGRESS_H, PROMPTS_TOP);
    for (int i = first; i < g_count && y < PROMPTS_TOP; i++, y += BOX_H)
        DrawBox(i, y);
    Draw_ClipRows(0, SCREEN_HEIGHT);
    Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, PROGRESS_H, BG_TOP);

    // Score on the right, total unlocks on the left, the progress bar between them.
    snprintf(text, sizeof(text), "%d/%d pts", g->earned, g->points);
    int right = BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1);
    Draw_Text(GFX_BOTTOM, right, 5, 1, GOLD, text, 0);
    snprintf(text, sizeof(text), "%d/%d unlocked", g->unlocked, g->total);
    int w = Draw_Text(GFX_BOTTOM, MARGIN, 5, 1, g->unlocked == g->total ? GREEN : WHITE, text, 0);
    DrawProgressBar(GFX_BOTTOM, MARGIN + w + 8, 5 + (LINE_H - BAR_H) / 2 + 1, right - 8 - (MARGIN + w + 8), BAR_H,
                    g->unlocked, g->total);

    DrawPrompts();
    if (g_count == 0)
    {
        if (loaded)
            Draw_Text(GFX_BOTTOM, MARGIN, PROGRESS_H + 8, 1, WHITE, "No achievements for this game.", 0);
        return;
    }

    // Scrollbar down the left edge, rounded.
    int track = LIST_H - 4;
    Draw_RoundRect(GFX_BOTTOM, 3, PROGRESS_H + 2, SCROLL_W, track, SCROLL_W / 2, DARK);
    if (g_count > BOX_ROWS)
        DrawScrollbar(GFX_BOTTOM, 3, PROGRESS_H + 2, track, LIST_H, scroll, g_count * BOX_H);
    else
        Draw_RoundRect(GFX_BOTTOM, 3, PROGRESS_H + 2, SCROLL_W, track, SCROLL_W / 2, SCROLLBAR);
}

// An achievement done in parts, under its description in the full view: how many are done, then
// each part, green when done (two columns when one isn't enough, left to right; past the room they
// scroll: Ui_PartsView, with which ones show at the right of the heading).
static void DrawParts(int i, int x, int y, int width)
{
    char text[64];
    int  parts = g_partsTotal[i], first = g_partFirst[i];

    snprintf(text, sizeof(text), "Parts: %u of %d done", g_partsDone[i], parts);
    Draw_Text(GFX_BOTTOM, x, y, 1, WHITE, text, 0);
    int top = y + DETAIL_LINE + 2, rows = (PROMPT_Y - 4 - top) / DETAIL_LINE;
    if (rows < 1)
        return;
    PartsView v;
    Ui_PartsView(i, rows, top, DETAIL_LINE, &v);
    if (v.lines > v.rows)
    {
        snprintf(text, sizeof(text), "%d-%d of %d", v.first + 1, v.first + v.count, parts);
        Draw_Text(GFX_BOTTOM, x + width - Draw_TextWidth(text, 1), y, 1, GREY, text, 0);
    }
    int columnW = width / v.columns;
    for (int k = 0; k < v.count; k++)
    {
        int part = first + v.first + k;
        Ui_Ellipsize(text, sizeof(text), g_partNames[part], columnW - 8);
        Draw_Text(GFX_BOTTOM, x + (k % v.columns) * columnW, top + (k / v.columns) * DETAIL_LINE, 1,
                  g_partDone[part] ? GREEN : GREY, text, 0);
    }
}

// Achievement i in full, for names and descriptions too long for its box: its trophy,
// whether it's unlocked and its points, then the whole name and description (laid out as in
// the game's list, menu.c).
static void DrawDetails(int i)
{
    char text[32];
    bool unlocked = g_unlocked[i];
    const int x = DETAIL_MARGIN, width = BOTTOM_WIDTH - 2 * DETAIL_MARGIN;

    Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, PROGRESS_H, BG_TOP);      // the same background as the list
    Draw_Gradient(GFX_BOTTOM, PROGRESS_H, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);

    Draw_TrophyIcon(GFX_BOTTOM, x, DETAIL_MARGIN, Ui_AchievementIcon(i, unlocked));
    int textX = x + ICON_SIZE + 10;
    Draw_Text(GFX_BOTTOM, textX, DETAIL_MARGIN + 4, 1, unlocked ? GREEN : GREY, unlocked ? "Unlocked" : "Locked", 0);
    snprintf(text, sizeof(text), "%u pts", g_points[i]);
    Draw_Text(GFX_BOTTOM, textX, DETAIL_MARGIN + 22, 1, unlocked ? GOLD : GREY, text, 0);
    snprintf(text, sizeof(text), "%d of %d", i + 1, g_count);
    Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - DETAIL_MARGIN - Draw_TextWidth(text, 1), DETAIL_MARGIN + 4, 1, GREY, text, 0);
    if (g_missable[i])
        Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - DETAIL_MARGIN - Draw_TextWidth("Missable", 1), DETAIL_MARGIN + 22, 1,
                  unlocked ? GREY : MISSABLE, "Missable", 0);

    int y = Ui_DrawWrappedScaled(GFX_BOTTOM, x, DETAIL_MARGIN + ICON_SIZE + 10, width, DETAIL_NAME_LINE, 1,
                                 unlocked ? GREEN : WHITE, g_names[i], 3);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    y += 4;
    int parts = g_partsTotal[i], room = (PROMPT_Y - 4 - y) / DETAIL_LINE;
    char measured[32];
    bool progress = parts == 0 && Ui_Measured(i, true, measured, sizeof(measured));
    if (progress && room > 1)
        room--;                                 // a line for its progress
    y = Ui_DrawWrapped(GFX_BOTTOM, x, y, width, DETAIL_LINE, LIGHT, description,
                       parts > 0 && room > DETAIL_PART_LINES ? DETAIL_PART_LINES : room);
    if (parts > 0)
        DrawParts(i, x, y + 6, width);
    if (progress)
    {
        char line[48];
        snprintf(line, sizeof(line), "Progress: %s", measured);
        Draw_Text(GFX_BOTTOM, x, y + 6, 1, WHITE, line, 0);
    }
    DrawPrompts();
}

// A stat: its label on the left, "done/total" on the right in colour value, a bar under them
// filled that far in colour fill.
static void DrawStat(int y, const char *label, int done, int total, Color value, Color fill)
{
    char text[32];
    snprintf(text, sizeof(text), "%d/%d", done, total);
    Draw_Text(GFX_BOTTOM, MARGIN, y, 1, GREY, label, 0);
    Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), y, 1, value, text, 0);
    Draw_RoundRect(GFX_BOTTOM, MARGIN, y + 18, BOTTOM_WIDTH - 2 * MARGIN, BAR_H, BAR_H / 2, DARK);
    if (total > 0 && done > 0)
    {
        int width = (BOTTOM_WIDTH - 2 * MARGIN) * done / total;
        Draw_RoundRect(GFX_BOTTOM, MARGIN, y + 18, width > BAR_H ? width : BAR_H, BAR_H, BAR_H / 2, fill);
    }
}

// While a game is being chosen: the highlighted game's stats (its unlocks and points, the
// latest unlocks), then every game's added up.
static void DrawStats(int game, bool loaded)
{
    char     text[64];
    UiTotals all;

    Draw_Gradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    Ui_Totals(&all);
    if (Ui_IsAll(game))
    {
        // Every game, added up; A opens the Library.
        int notStarted = 0;
        for (int i = 0; i < g_gameCount; i++)
            notStarted += g_games[i].unlocked == 0;
        snprintf(text, sizeof(text), "All %d games", g_gameCount);
        Draw_Text(GFX_BOTTOM, MARGIN, 6, 1, WHITE, text, 0);
        DrawStat(28, "Achievements", all.unlocked, all.total, WHITE, GREEN);
        DrawStat(60, "Points", all.earned, all.points, GOLD, GOLD);
        snprintf(text, sizeof(text), "%d of %d", all.complete, g_gameCount);
        Draw_Text(GFX_BOTTOM, MARGIN, 94, 1, GREY, "Games complete", 0);
        Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 94, 1, WHITE, text, 0);
        snprintf(text, sizeof(text), "%d of %d", notStarted, g_gameCount);
        Draw_Text(GFX_BOTTOM, MARGIN, 116, 1, GREY, "Not started", 0);
        Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 116, 1, WHITE, text, 0);
        char about[128];
        snprintf(about, sizeof(about), "Home shows the %d games played most recently. All of them are in the Library, "
                 "with search, sorting and filters.", HOME_GAMES);
        Ui_DrawWrapped(GFX_BOTTOM, MARGIN, 148, BOTTOM_WIDTH - 2 * MARGIN, LINE_H + 3, LIGHT, about, 3);
        DrawPrompts();
        return;
    }
    if (game < RowGames())
    {
        const Game *g = &g_games[game];
        bool complete = g->total > 0 && g->unlocked == g->total;
        // Its name, and how long it's been played at the right (when the 3DS's play log says).
        char played[32];
        int  nameW = BOTTOM_WIDTH - 2 * MARGIN;
        Ui_PlayTime(game, played, sizeof(played));
        if (played[0] != '\0')
        {
            char line[48];
            snprintf(line, sizeof(line), "%s played", played);
            int lineW = Draw_TextWidth(line, 1);
            Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - lineW, 6, 1, GREY, line, 0);
            nameW -= lineW + 12;
        }
        Ui_Ellipsize(text, sizeof(text), g->title, nameW);
        Draw_Text(GFX_BOTTOM, MARGIN, 6, 1, WHITE, text, 0);
        DrawStat(28, "Achievements", g->unlocked, g->total, complete ? GREEN : WHITE, complete ? GOLD : GREEN);
        DrawStat(60, "Points", g->earned, g->points, GOLD, GOLD);

        // The latest unlocks, newest first.
        Draw_Text(GFX_BOTTOM, MARGIN, 94, 1, GREY, "Recently unlocked", 0);
        if (!loaded)
            Draw_Text(GFX_BOTTOM, MARGIN, 114, 1, GREY, "Loading...", 0);
        else if (g_recentCount == 0)
            Draw_Text(GFX_BOTTOM, MARGIN, 114, 1, GREY, "None yet.", 0);
        for (int k = 0; loaded && k < g_recentCount; k++)
        {
            int i = g_recent[k], y = 112 + 23 * k;
            Draw_TrophyScaled(GFX_BOTTOM, MARGIN, y, 20, Ui_AchievementIcon(i, true));
            snprintf(text, sizeof(text), "%u pts", g_points[i]);
            int px = BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1);
            Draw_Text(GFX_BOTTOM, px, y + 3, 1, GOLD, text, 0);
            char name[80];
            Ui_Ellipsize(name, sizeof(name), g_names[i], px - 8 - (MARGIN + 28));
            Draw_Text(GFX_BOTTOM, MARGIN + 28, y + 3, 1, GREEN, name, 0);
        }
    }

    else if (Ui_IsStore(game))
    {
        // The store: the Play Coins to spend, what's for sale, what's been bought.
        int count = Store_Count(), owned = Store_OwnedCount();
        Draw_Text(GFX_BOTTOM, MARGIN, 6, 1, WHITE, "Store", 0);
        if (g_coins >= 0)
        {
            DrawCoin(GFX_BOTTOM, MARGIN, 29, true);
            snprintf(text, sizeof(text), "%d Play Coins", g_coins);
            Draw_Text(GFX_BOTTOM, MARGIN + COIN_SIZE + COIN_GAP, 28, 1, GOLD, text, 0);
        }
        else
            Draw_Text(GFX_BOTTOM, MARGIN, 28, 1, GREY, "Couldn't read your Play Coins", 0);
        if (count > 0)
            snprintf(text, sizeof(text), "%d item%s", count, count == 1 ? "" : "s");
        else
            snprintf(text, sizeof(text), "Nothing yet");
        Draw_Text(GFX_BOTTOM, MARGIN, 54, 1, GREY, "For sale", 0);
        Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 54, 1, WHITE, text, 0);
        if (count > 0)
        {
            snprintf(text, sizeof(text), "%d of %d", owned, count);
            Draw_Text(GFX_BOTTOM, MARGIN, 72, 1, GREY, "Bought", 0);
            Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 72, 1, WHITE, text, 0);
        }
        snprintf(text, sizeof(text), "Achievements earn %d Play Coins for every %d points.", REWARD_COINS, REWARD_POINTS);
        Ui_DrawWrapped(GFX_BOTTOM, MARGIN, 100, BOTTOM_WIDTH - 2 * MARGIN, LINE_H + 3, LIGHT, text, 2);
    }

    // Every game.
    snprintf(text, sizeof(text), "%d/%d unlocked", all.unlocked, all.total);
    Draw_Text(GFX_BOTTOM, MARGIN, 184, 1, GREY, "All games", 0);
    Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 184, 1, WHITE, text, 0);
    snprintf(text, sizeof(text), "%d/%d pts, %d of %d complete", all.earned, all.points, all.complete, g_gameCount);
    Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 200, 1, GREY, text, 0);

    DrawPrompts();
}

// One item for sale, laid out like an achievement's box: icon | name, price / description.
// Bought ones say so in green; ones there aren't enough coins for have a grey price. A locked
// one says "Locked", and what unlocks it comes before its description.
static void DrawStoreBox(int i, int y)
{
    const StoreItem *item = Store_Item(i);
    bool owned = Store_Owned(i);
    const char *needs = Store_Needs(i);
    char text[80];
    int  right = BOTTOM_WIDTH - MARGIN, priceX;

    if (i == g_selected)
        Draw_RoundRing(GFX_BOTTOM, SELECT_X, y, SELECT_W, BOX_H, SELECT_RADIUS, SELECT_LINE, WHITE, 16);
    Draw_TrophyIcon(GFX_BOTTOM, BOX_ICON_X, y + (BOX_H - ICON_SIZE) / 2, Ui_StoreIcon(i));

    if (owned)
    {
        priceX = right - Draw_TextWidth("Owned", 1);
        Draw_Text(GFX_BOTTOM, priceX, y + 6, 1, GREEN, "Owned", 0);
    }
    else if (needs != NULL)
    {
        priceX = right - Draw_TextWidth("Locked", 1);
        Draw_Text(GFX_BOTTOM, priceX, y + 6, 1, GREY, "Locked", 0);
    }
    else if (item->price == 0)
    {
        priceX = right - Draw_TextWidth("Free", 1);
        Draw_Text(GFX_BOTTOM, priceX, y + 6, 1, GOLD, "Free", 0);
    }
    else
    {
        bool affordable = g_coins >= item->price;
        snprintf(text, sizeof(text), "%d", item->price);
        priceX = right - Draw_TextWidth(text, 1) - COIN_GAP - COIN_SIZE;
        DrawCoin(GFX_BOTTOM, priceX, y + 7, affordable);
        Draw_Text(GFX_BOTTOM, priceX + COIN_SIZE + COIN_GAP, y + 6, 1, affordable ? GOLD : GREY, text, 0);
    }

    char name[80];
    Ui_Ellipsize(name, sizeof(name), item->name, priceX - 6 - BOX_TEXT_X);
    Draw_Text(GFX_BOTTOM, BOX_TEXT_X, y + 6, 1, owned ? GREEN : needs != NULL ? LIGHT : WHITE, name, 0);
    if (needs != NULL)
    {
        Ui_Ellipsize(text, sizeof(text), needs, BOX_TEXT_W);
        Draw_Text(GFX_BOTTOM, BOX_TEXT_X, y + 24, 1, HINT, text, 0);
        Ui_DrawWrapped(GFX_BOTTOM, BOX_TEXT_X, y + 24 + LINE_H + 2, BOX_TEXT_W, LINE_H + 2, GREY, item->description, 1);
    }
    else
        Ui_DrawWrapped(GFX_BOTTOM, BOX_TEXT_X, y + 24, BOX_TEXT_W, LINE_H + 2, GREY, item->description, 2);
}

// The store's list: the Play Coins to spend, then what's for sale (g_count items), scrolled
// like the achievements.
static void DrawStore(int scroll, bool loaded)
{
    char text[96];

    Draw_Gradient(GFX_BOTTOM, PROGRESS_H, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    int first = scroll / BOX_H;
    int y = PROGRESS_H - scroll % BOX_H;
    Draw_ClipRows(PROGRESS_H, PROMPTS_TOP);
    for (int i = first; i < g_count && y < PROMPTS_TOP; i++, y += BOX_H)
        DrawStoreBox(i, y);
    Draw_ClipRows(0, SCREEN_HEIGHT);
    Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, PROGRESS_H, BG_TOP);

    if (g_coins >= 0)
    {
        DrawCoin(GFX_BOTTOM, MARGIN, 6, true);
        snprintf(text, sizeof(text), "%d Play Coins", g_coins);
        Draw_Text(GFX_BOTTOM, MARGIN + COIN_SIZE + COIN_GAP, 5, 1, GOLD, text, 0);
    }
    else if (loaded)
        Draw_Text(GFX_BOTTOM, MARGIN, 5, 1, GREY, "Couldn't read your Play Coins", 0);
    if (g_count > 0)
    {
        snprintf(text, sizeof(text), "%d of %d bought", Store_OwnedCount(), g_count);
        Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 5, 1, GREY, text, 0);
    }
    DrawPrompts();

    if (g_count == 0)
    {
        if (loaded)
        {
            int below = Ui_DrawWrapped(GFX_BOTTOM, MARGIN, PROGRESS_H + 8, BOTTOM_WIDTH - 2 * MARGIN, LINE_H + 3, WHITE,
                                       "Nothing for sale yet.", 1);
            below = Ui_DrawWrapped(GFX_BOTTOM, MARGIN, below + 4, BOTTOM_WIDTH - 2 * MARGIN, LINE_H + 3, LIGHT,
                                   "Things to spend your Play Coins on will show up here in an update.", 3);
            snprintf(text, sizeof(text), "Achievements earn %d for every %d points.", REWARD_COINS, REWARD_POINTS);
            Ui_DrawWrapped(GFX_BOTTOM, MARGIN, below + 8, BOTTOM_WIDTH - 2 * MARGIN, LINE_H + 3, GREY, text, 2);
        }
        return;
    }

    // Scrollbar down the left edge, rounded.
    int track = LIST_H - 4;
    Draw_RoundRect(GFX_BOTTOM, 3, PROGRESS_H + 2, SCROLL_W, track, SCROLL_W / 2, DARK);
    if (g_count > BOX_ROWS)
        DrawScrollbar(GFX_BOTTOM, 3, PROGRESS_H + 2, track, LIST_H, scroll, g_count * BOX_H);
    else
        Draw_RoundRect(GFX_BOTTOM, 3, PROGRESS_H + 2, SCROLL_W, track, SCROLL_W / 2, SCROLLBAR);
}

static void DrawBottom(int game, int scroll, bool details, bool loaded)
{
    if (g_picking)
        DrawStats(game, loaded);
    else if (Ui_IsStore(game))
        DrawStore(scroll, loaded);
    else if (game >= g_gameCount)
        Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, BLACK);
    else if (details)
        DrawDetails(g_selected);
    else
        DrawBoxes(&g_games[game], scroll, loaded);
}

// A message over the top screen: a dark panel, gold-edged for notices, red for problems.
static void DrawPopup(bool alone)
{
    static const Color PANEL = { 22, 22, 28 };
    PopupText t;
    char      text[64], button[48];

    (void)alone;
    Ui_PopupText(&t);
    const int w = 376, h = t.centred && t.emphasizeFirst ? 76 + 16 * (t.lineCount - 1) + (t.buttonA != NULL ? 18 : 0)
                                                        : t.problem ? 150 : 100;
    const int x = (TOP_WIDTH - w) / 2, y = (SCREEN_HEIGHT - h) / 2;

    Draw_Depth(DEPTH_POPUP);
    Draw_RoundRect(GFX_TOP, x - 2, y - 2, w + 4, h + 4, 12, t.problem ? RED : ACCENT);
    Draw_RoundRect(GFX_TOP, x, y, w, h, 10, PANEL);
    Draw_Text(GFX_TOP, (TOP_WIDTH - Draw_TextWidth(t.title, 2)) / 2, y + 12, 2, WHITE, t.title, 0);

    if (t.centred)
    {
        int top = t.emphasizeFirst ? 46 : t.lineCount == 2 ? 40 : 44;
        for (int i = 0; i < t.lineCount; i++)
            Draw_Text(GFX_TOP, (TOP_WIDTH - Draw_TextWidth(t.lines[i], 1)) / 2, y + top + 16 * i, 1,
                      i == 0 && t.emphasizeFirst ? WHITE : GREY, t.lines[i], 0);
        if (t.progress)
            DrawProgressBar(GFX_TOP, x + 24, y + 66, w - 48, 6, t.done, t.total);
    }
    else
    {
        snprintf(text, sizeof(text), "Error 0x%08lX", t.code);
        Draw_Text(GFX_TOP, x + 12, y + 44, 1, GREY, text, 0);
        for (int i = 0; i < t.lineCount; i++)
            Draw_Text(GFX_TOP, x + 12, y + 64 + 14 * i, 1, i == 0 ? WHITE : GREY, t.lines[i], 0);
    }

    if (t.buttonA != NULL && t.buttonB != NULL)
        snprintf(button, sizeof(button), "A: %s   B: %s", t.buttonA, t.buttonB);
    else if (t.buttonA != NULL)
        snprintf(button, sizeof(button), "A: %s", t.buttonA);
    else
        button[0] = '\0';
    Draw_Text(GFX_TOP, (TOP_WIDTH - Draw_TextWidth(button, 1)) / 2, y + h - 18, 1, HINT, button, 0);
}

// The share screen's top: the image exactly as it's shared, still (no light running around
// the icon), on black.
static void DrawShareTop(void)
{
    ShareView v;
    Share_View(&v);
    Draw_Image(GFX_TOP, (TOP_WIDTH - SHARE_PREVIEW) / 2, 0, SHARE_PREVIEW, SHARE_PREVIEW, v.preview);
}

static void Centered(int y, Color color, const char *text)
{
    Draw_Text(GFX_BOTTOM, (BOTTOM_WIDTH - Draw_TextWidth(text, 1)) / 2, y, 1, color, text, 0);
}

// The share screen's bottom, on black: the QR code and what to do with it, or why there isn't one.
static void DrawShareBottom(void)
{
    ShareView v;
    Share_View(&v);
    Color tone = v.tone == SHARE_GOOD ? GREEN : v.tone == SHARE_BAD ? RED : GREY;

    if (v.state == SHARE_OPENING)
    {
        Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, BLACK);
        Draw_Text(GFX_BOTTOM, (BOTTOM_WIDTH - Draw_TextWidth("Making the image...", 1)) / 2,
                  (SCREEN_HEIGHT - LINE_H) / 2, 1, WHITE, "Making the image...", 0);
        return;
    }
    if (v.state == SHARE_SERVING)
    {
        int total = v.qrSize + 2 * QR_QUIET;
        int module = QR_HEIGHT / total > 6 ? 6 : QR_HEIGHT / total;
        int box = total * module, x = (BOTTOM_WIDTH - box) / 2, y = 4;

        Draw_Rect(GFX_BOTTOM, x, y, box, box, WHITE);
        for (int my = 0; my < v.qrSize; my++)
            for (int mx = 0; mx < v.qrSize; mx++)
                if (Share_QrModule(mx, my))
                    Draw_Rect(GFX_BOTTOM, x + (QR_QUIET + mx) * module, y + (QR_QUIET + my) * module, module, module, BLACK);

        int ty = y + box + 5;
        Centered(ty, WHITE, "Scan with a phone on the same Wi-Fi");
        Centered(ty + 15, GREY, v.url);
        if (v.status[0] != '\0')
            Centered(ty + 34, tone, v.status);
    }
    else if (v.state == SHARE_MAKING)
    {
        Centered(100, WHITE, "Getting the image ready...");
        if (v.status[0] != '\0')
            Centered(124, tone, v.status);
    }
    else if (v.state == SHARE_NO_MEMORY)
    {
        const char *title = "Couldn't make the image";
        Draw_Text(GFX_BOTTOM, (BOTTOM_WIDTH - Draw_TextWidth(title, 2)) / 2, 24, 2, RED, title, 0);
        Centered(70, GREY, "There wasn't enough memory for it.");
        DrawPrompts();
        return;
    }
    else
    {
        bool failed = v.state == SHARE_SERVER_FAILED;
        const char *title = failed ? "Couldn't start sharing" : "No Wi-Fi connection";
        Draw_Text(GFX_BOTTOM, (BOTTOM_WIDTH - Draw_TextWidth(title, 2)) / 2, 24, 2, failed ? RED : WHITE, title, 0);
        if (failed)
            Centered(70, GREY, "See /achievements/share.log for why.");
        else
        {
            Centered(70, GREY, "Connect the 3DS to Wi-Fi to send the image");
            Centered(85, GREY, "to your phone. It's sent from the 3DS itself,");
            Centered(100, GREY, "so the phone must be on the same network.");
        }
        Centered(136, GREY, "Press A to save it to the SD card instead.");
        if (v.status[0] != '\0')
            Centered(160, tone, v.status);
    }

    DrawPrompts();
}

// The settings (X) on the bottom screen: a box each, like the achievements', with its name, its
// value (on green, off red) and what it does; the highlighted one outlined. Scrolled in pixels
// (g_menuScrollPixels), so a drag moves the boxes with the stylus.
static void DrawSettingsBottom(int item)
{
    const int count = Ui_MenuCount(), rows = LIST_H / BOX_H, scroll = g_menuScrollPixels;
    Draw_Gradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    Draw_Text(GFX_BOTTOM, MARGIN, 5, 1, WHITE, Ui_MenuTitle(), 0);
    Draw_ClipRows(PROGRESS_H, PROGRESS_H + rows * BOX_H);
    for (int i = scroll / BOX_H; i < count; i++)
    {
        UiSetting set;
        int y = PROGRESS_H + i * BOX_H - scroll;
        if (y >= PROGRESS_H + rows * BOX_H)
            break;
        Ui_Setting(i, &set);
        if (i == item)
            Draw_RoundRing(GFX_BOTTOM, SELECT_X, y, SELECT_W, BOX_H, SELECT_RADIUS, SELECT_LINE, WHITE, 16);
        // Choices (a theme, the buttons, a sound set) in yellow, on/off in green/red. Check for
        // updates: up to date green, something to get yellow, a check under way grey.
        bool choice = g_menu != MENU_SETTINGS || i == SETTING_THEME || i == SETTING_HOTKEY || (i == SETTING_SOUNDS && set.on) ||
                      (i == SETTING_UPDATES && (g_updates == UPDATES_APP || g_updates == UPDATES_FILES));
        Color value = choice ? HINT : g_menu == MENU_SETTINGS && i == SETTING_UPDATES && g_updates == UPDATES_CHECKING ? GREY
                    : set.on ? GREEN : RED;
        int vx = BOTTOM_WIDTH - MARGIN - 4 - Draw_TextWidth(set.value, 1);
        Draw_Text(GFX_BOTTOM, vx, y + 6, 1, value, set.value, 0);
        Draw_Text(GFX_BOTTOM, BOX_LEFT + 8, y + 6, 1, WHITE, set.name, 0);
        Ui_DrawWrapped(GFX_BOTTOM, BOX_LEFT + 8, y + 24, BOTTOM_WIDTH - MARGIN - 4 - (BOX_LEFT + 8), LINE_H + 2, GREY,
                       set.description, 2);
    }
    Draw_ClipRows(0, SCREEN_HEIGHT);
    if (count > rows)
        DrawScrollbar(GFX_BOTTOM, 3, PROGRESS_H + 2, rows * BOX_H - 4, rows * BOX_H, scroll, count * BOX_H);
    DrawPrompts();
}

// ---- The Library (theme API 11): the highlighted game on the top screen; on the bottom, a search
// field and a sort button over a grid of every game (or the sort and filter sheet).

#define LIB_ICON        104             // top screen: the highlighted game's icon
#define LIB_ICON_X      22
#define LIB_ICON_Y      64
#define LIB_TEXT_X      142
#define LIB_TEXT_W      (TOP_WIDTH - 12 - LIB_TEXT_X)
#define TOOL_Y          5               // bottom screen: the search field and the sort button
#define TOOL_H          19
#define SEARCH_X        6
#define SEARCH_W        192
#define SORT_X          204
#define SORT_W          (BOTTOM_WIDTH - 6 - SORT_X)
#define GRID_COLS       5               // the games
#define GRID_ROWS       3
#define GRID_CELL       60
#define GRID_X          10
#define GRID_Y          30
#define SHEET_LINE_Y    46              // the sort and filter sheet's lines
#define SHEET_PITCH     30
#define SHEET_LINE_H    26
#define SHEET_COL_W     148

// A label at the left and a value at the right of a row of the top screen, and a bar under it.
static void DrawTopStat(int y, const char *label, const char *value, Color valueColor, int done, int total, Color fill)
{
    Draw_TextShadow(GFX_TOP, LIB_TEXT_X, y, 1, LIGHT, label, 0);
    Draw_TextShadow(GFX_TOP, LIB_TEXT_X + LIB_TEXT_W - Draw_TextWidth(value, 1), y, 1, valueColor, value, 0);
    if (total < 0)
        return;
    Draw_RoundRect(GFX_TOP, LIB_TEXT_X, y + 17, LIB_TEXT_W, 5, 2, DARK);
    if (total > 0 && done > 0)
    {
        int fill_ = LIB_TEXT_W * done / total;
        Draw_RoundRect(GFX_TOP, LIB_TEXT_X, y + 17, fill_ > 5 ? fill_ : 5, 5, 2, fill);
    }
}

static void DrawLibraryTop(int game, int heroLevel)
{
    char text[64];
    if (ThemeListShown())
    {
        DrawThemeListTop(heroLevel);
        return;
    }
    Draw_Depth(0);
    if (heroLevel == 0)
        Draw_Rect(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, BLACK);
    DrawHints(false);
    DrawStatusBar();
    if (game < 0)
    {
        Draw_FrameShineOff();
        const char *line = g_libraryQuery[0] != '\0' ? "No games match your search." : "No games to show.";
        Draw_TextShadow(GFX_TOP, (TOP_WIDTH - Draw_TextWidth(line, 1)) / 2, 108, 1, WHITE, line, 0);
        return;
    }
    const Game *g = &g_games[game];
    bool complete = g->total > 0 && g->unlocked == g->total;

    // The icon in a gold frame with the light running around it, as Home's selected tile.
    Draw_Depth(DEPTH_SELECTED);
    Draw_Shadow(GFX_TOP, LIB_ICON_X - 2, LIB_ICON_Y - 2, LIB_ICON + 4, LIB_ICON + 4, TILE_RADIUS(LIB_ICON) + 2, SHADOW_BLUR,
                SHADOW_DROP, SHADOW_STRENGTH, DEPTH_SELECTED);
    DrawTile(g, LIB_ICON_X, LIB_ICON_Y, LIB_ICON, 0, &ACCENT, false);
    Draw_FrameShine(GFX_TOP, LIB_ICON_X - 2, LIB_ICON_Y - 2, LIB_ICON + 4, LIB_ICON + 4, TILE_RADIUS(LIB_ICON) + 2, 2, ACCENT,
                    SHINE);
    Draw_Depth(0);

    // Its name (two lines at most), achievements, points, when it was last played.
    int y = Ui_DrawWrappedScaled(GFX_TOP, LIB_TEXT_X, 62, LIB_TEXT_W, 2 * LINE_H, 2, WHITE, g->title, 2) + 6;
    snprintf(text, sizeof(text), "%d/%d", g->unlocked, g->total);
    DrawTopStat(y, "Achievements", text, complete ? GREEN : WHITE, g->unlocked, g->total, complete ? GOLD : GREEN);
    snprintf(text, sizeof(text), "%d/%d", g->earned, g->points);
    DrawTopStat(y + 28, "Points", text, GOLD, g->earned, g->points, GOLD);
    Ui_LastPlayed(game, text, sizeof(text));
    DrawTopStat(y + 56, "Last played", text, WHITE, 0, -1, WHITE);
    Ui_PlayTime(game, text, sizeof(text));
    if (text[0] != '\0')
        DrawTopStat(y + 74, "Play time", text, WHITE, 0, -1, WHITE);
}

// A magnifying glass with its top left at x, y.
static void DrawMagnifier(int x, int y, Color color)
{
    Draw_RoundRing(GFX_BOTTOM, x, y, 9, 9, 4, 2, color, 16);
    for (int k = 0; k < 3; k++)
        Draw_Rect(GFX_BOTTOM, x + 7 + k, y + 7 + k, 2, 2, color);
}

// The search field (what was searched for, or how many games there are to search) and the sort
// button (how they're sorted, and any filter).
static void DrawToolbar(void)
{
    char text[64];
    Draw_RoundRect(GFX_BOTTOM, SEARCH_X, TOOL_Y, SEARCH_W, TOOL_H, TOOL_H / 2, FIELD);
    DrawMagnifier(SEARCH_X + 8, TOOL_Y + 5, g_libraryQuery[0] != '\0' ? LIGHT : GREY);
    int right = SEARCH_X + SEARCH_W - 6;
    if (g_libraryQuery[0] != '\0')
    {
        // An x that clears it (B), and how many games it found.
        int cx = right - 12;
        Draw_RoundRect(GFX_BOTTOM, cx, TOOL_Y + 3, 13, 13, 6, (Color){ 80, 80, 92 });
        for (int k = 0; k < 5; k++)
        {
            Draw_Rect(GFX_BOTTOM, cx + 4 + k, TOOL_Y + 7 + k, 1, 1, WHITE);
            Draw_Rect(GFX_BOTTOM, cx + 8 - k, TOOL_Y + 7 + k, 1, 1, WHITE);
        }
        snprintf(text, sizeof(text), "%d of %d", g_libraryCount, g_gameCount);
        int countX = cx - 6 - Draw_TextWidth(text, 1);
        Draw_Text(GFX_BOTTOM, countX, TOOL_Y + 2, 1, GREY, text, 0);
        char query[48];
        Ui_Ellipsize(query, sizeof(query), g_libraryQuery, countX - 6 - (SEARCH_X + 24));
        Draw_Text(GFX_BOTTOM, SEARCH_X + 24, TOOL_Y + 2, 1, WHITE, query, 0);
    }
    else
    {
        snprintf(text, sizeof(text), "Search %d game%s", g_gameCount, g_gameCount == 1 ? "" : "s");
        Draw_Text(GFX_BOTTOM, SEARCH_X + 24, TOOL_Y + 2, 1, GREY, text, 0);
        Draw_RoundRect(GFX_BOTTOM, right - 14, TOOL_Y + 3, 14, 13, 3, KEY);
        Draw_Text(GFX_BOTTOM, right - 14 + 3, TOOL_Y + 4, 1, WHITE, "Y", 0);      // (its ink centred in the key)
    }

    static const char *const SHORT[SORT_COUNT] = { "Recent", "Name", "Most done", "Least done", "Points" };
    Draw_RoundRect(GFX_BOTTOM, SORT_X, TOOL_Y, SORT_W, TOOL_H, TOOL_H / 2, FIELD);
    for (int k = 0; k < 3; k++)
        Draw_RoundRect(GFX_BOTTOM, SORT_X + 9, TOOL_Y + 5 + 4 * k, 10 - 3 * k, 2, 1, LIGHT);
    if (g_libraryShow != SHOW_ALL)
        snprintf(text, sizeof(text), "%s \xB7 %s", SHORT[g_librarySort], Ui_ShowName(g_libraryShow));
    else
        snprintf(text, sizeof(text), "%s", SHORT[g_librarySort]);
    char label[64];
    Ui_Ellipsize(label, sizeof(label), text, SORT_W - 32);
    Draw_Text(GFX_BOTTOM, SORT_X + 25, TOOL_Y + 2, 1, LIGHT, label, 0);
}

// One game in the grid: its icon (or its title in a grey box), a bar under it (gold when every
// achievement is unlocked, with a gold dot at its corner), a gold frame when it's highlighted.
static void DrawGridGame(const Game *g, int x, int y, bool highlighted)
{
    const int size = ICON_SIZE, radius = TILE_RADIUS(size);
    bool complete = g->total > 0 && g->unlocked == g->total;
    if (g->hasIcon)
        Draw_IconScaled(GFX_BOTTOM, x, y, size, radius, g->icon, 0, highlighted ? &ACCENT : NULL, 0);
    else
    {
        if (highlighted)
            Draw_RoundRect(GFX_BOTTOM, x - DRAW_FRAME, y - DRAW_FRAME, size + 2 * DRAW_FRAME, size + 2 * DRAW_FRAME,
                           radius + DRAW_FRAME, ACCENT);
        // No icon (a game card that isn't in): its initials, large.
        char initials[3] = { 0 };
        int  n = 0;
        for (const char *c = g->title; *c != '\0' && n < 2; c++)
        {
            bool start = c == g->title || c[-1] == ' ' || c[-1] == ':' || c[-1] == '-';
            if (start && ((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || (unsigned char)*c >= 0xC0))
                initials[n++] = *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c;
        }
        Draw_RoundRect(GFX_BOTTOM, x, y, size, size, radius, DARK);
        Draw_Text(GFX_BOTTOM, x + (size - Draw_TextWidth(initials, 2)) / 2, y + (size - 2 * LINE_H) / 2, 2, LIGHT, initials, 0);
    }
    DrawProgressBar(GFX_BOTTOM, x, y + size + 4, size, 4, g->unlocked, g->total);
    if (complete)
    {
        Draw_RoundRect(GFX_BOTTOM, x + size - 9, y - 4, 13, 13, 6, BG_TOP);
        Draw_RoundRect(GFX_BOTTOM, x + size - 7, y - 2, 9, 9, 4, GOLD);
    }
}

// The sort and filter sheet: Sort by in one column, Show in the other, the chosen line of each
// with a filled circle, the highlighted line outlined.
static void DrawSortSheet(void)
{
    char text[32];
    Draw_Text(GFX_BOTTOM, MARGIN, 6, 1, WHITE, "Sort and filter", 0);
    snprintf(text, sizeof(text), "%d game%s", g_libraryCount, g_libraryCount == 1 ? "" : "s");
    Draw_Text(GFX_BOTTOM, BOTTOM_WIDTH - MARGIN - Draw_TextWidth(text, 1), 6, 1, GREY, text, 0);
    for (int column = 0; column < 2; column++)
    {
        int x = MARGIN + column * (SHEET_COL_W + MARGIN), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
        Draw_Text(GFX_BOTTOM, x + 4, 28, 1, GREY, column == 0 ? "Sort by" : "Show", 0);
        for (int k = 0; k < lines; k++)
        {
            int  y = SHEET_LINE_Y + k * SHEET_PITCH, line = column == 0 ? k : SORT_COUNT + k;
            bool chosen = column == 0 ? k == g_librarySort : k == g_libraryShow;
            if (line == g_sortCursor)
                Draw_RoundRing(GFX_BOTTOM, x, y, SHEET_COL_W, SHEET_LINE_H, 7, 2, WHITE, 16);
            Draw_RoundRing(GFX_BOTTOM, x + 8, y + 7, 12, 12, 6, 2, chosen ? ACCENT : GREY, 16);
            if (chosen)
                Draw_RoundRect(GFX_BOTTOM, x + 11, y + 10, 6, 6, 3, ACCENT);
            Draw_Text(GFX_BOTTOM, x + 26, y + 6, 1, chosen ? WHITE : LIGHT, column == 0 ? Ui_SortName(k) : Ui_ShowName(k), 0);
        }
    }
}

static void DrawLibraryBottom(void)
{
    Draw_Gradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    if (g_sortOpen)
    {
        DrawSortSheet();
        DrawPrompts();
        return;
    }
    DrawToolbar();
    if (g_libraryCount == 0)
    {
        const char *line = "No games match.";
        const char *hint = g_libraryQuery[0] != '\0' ? "B clears the search." : "SELECT changes what's shown.";
        Draw_Text(GFX_BOTTOM, (BOTTOM_WIDTH - Draw_TextWidth(line, 1)) / 2, 100, 1, WHITE, line, 0);
        Draw_Text(GFX_BOTTOM, (BOTTOM_WIDTH - Draw_TextWidth(hint, 1)) / 2, 118, 1, GREY, hint, 0);
    }
    for (int k = 0; k < GRID_COLS * GRID_ROWS; k++)
    {
        int i = g_libraryTop * GRID_COLS + k;
        if (i >= g_libraryCount)
            break;
        int x = GRID_X + (k % GRID_COLS) * GRID_CELL + (GRID_CELL - ICON_SIZE) / 2;
        int y = GRID_Y + (k / GRID_COLS) * GRID_CELL + 2;
        DrawGridGame(&g_games[g_library[i]], x, y, i == g_librarySelected);
    }
    int rows = (g_libraryCount + GRID_COLS - 1) / GRID_COLS;
    DrawScrollbar(GFX_BOTTOM, 3, GRID_Y, GRID_ROWS * GRID_CELL, GRID_ROWS, g_libraryTop, rows);
    DrawPrompts();
}

static int LibraryAt(int x, int y)
{
    if (g_sortOpen)
    {
        for (int column = 0; column < 2; column++)
        {
            int left = MARGIN + column * (SHEET_COL_W + MARGIN), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
            for (int k = 0; k < lines; k++)
            {
                int top = SHEET_LINE_Y + k * SHEET_PITCH;
                if (x >= left && x < left + SHEET_COL_W && y >= top && y < top + SHEET_LINE_H)
                    return column == 0 ? k : SORT_COUNT + k;
            }
        }
        return LIBRARY_TAP_NONE;
    }
    if (y >= TOOL_Y && y < TOOL_Y + TOOL_H)
        return x < SORT_X ? LIBRARY_TAP_SEARCH : LIBRARY_TAP_SORT;
    if (x >= GRID_X && x < GRID_X + GRID_COLS * GRID_CELL && y >= GRID_Y && y < GRID_Y + GRID_ROWS * GRID_CELL)
    {
        int i = (g_libraryTop + (y - GRID_Y) / GRID_CELL) * GRID_COLS + (x - GRID_X) / GRID_CELL;
        return i < g_libraryCount ? i : LIBRARY_TAP_NONE;
    }
    return LIBRARY_TAP_NONE;
}

// The Store's top screen: the item highlighted in its list (its icon, name, price, what it is), or
// the store itself until its items are shown.
// A theme's picture (preview.h) at the left of the top screen, in a gold frame, and where the text
// beside it goes. Store item i's (store) or the theme list's line i; false if there's none.
#define PREVIEW_SHOWN_W 200
#define PREVIEW_SHOWN_H 120
#define PREVIEW_X       16
#define PREVIEW_Y       (STATUS_Y + PILL_H + (PILL_Y - STATUS_Y - PILL_H - PREVIEW_SHOWN_H) / 2)
#define PREVIEW_TEXT_X  (PREVIEW_X + PREVIEW_SHOWN_W + 14)
#define PREVIEW_TEXT_W  (TOP_WIDTH - 12 - PREVIEW_TEXT_X)
static bool DrawPreview(bool store, int i)
{
    Draw_Depth(DEPTH_SELECTED);
    bool shown = store ? Ui_DrawStorePreview(GFX_TOP, i, PREVIEW_X, PREVIEW_Y, PREVIEW_SHOWN_W, PREVIEW_SHOWN_H)
                       : Ui_DrawThemePreview(GFX_TOP, i, PREVIEW_X, PREVIEW_Y, PREVIEW_SHOWN_W, PREVIEW_SHOWN_H);
    if (shown)
        Draw_RoundRing(GFX_TOP, PREVIEW_X - 3, PREVIEW_Y - 3, PREVIEW_SHOWN_W + 6, PREVIEW_SHOWN_H + 6, 6, 2, ACCENT, 16);
    Draw_Depth(0);
    return shown;
}

// The settings' theme list over the usual top screen: the highlighted theme's picture, its name,
// whether it's in use and what it is.
static bool ThemeListShown(void)
{
    return g_settingsOpen && g_menu == MENU_THEMES;
}

static void DrawThemeListTop(int heroLevel)
{
    UiSetting set;
    Ui_Setting(g_settingsItem, &set);
    Draw_Depth(0);
    Draw_FrameShineOff();
    if (heroLevel == 0)
        Draw_Rect(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, BLACK);
    DrawHints(false);
    DrawStatusBar();
    bool picture = DrawPreview(false, g_settingsItem);
    int  x = picture ? PREVIEW_TEXT_X : MARGIN + 8, w = picture ? PREVIEW_TEXT_W : TOP_WIDTH - 2 * (MARGIN + 8);
    int  y = Ui_DrawWrappedScaled(GFX_TOP, x, picture ? PREVIEW_Y : 62, w, 2 * LINE_H, 2, WHITE, set.name, 2) + 6;
    if (set.value[0] != '\0')
    {
        Draw_TextShadow(GFX_TOP, x, y, 1, GREEN, set.value, 0);
        y += 20;
    }
    int lines = (PILL_Y - 4 - (y + 4)) / (LINE_H + 3);     // (above the hints)
    Ui_DrawWrapped(GFX_TOP, x, y + 4, w, LINE_H + 3, LIGHT, set.description, lines < 5 ? lines : 5);
}

static void DrawStoreTop(int heroLevel)
{
    char text[64];
    if (ThemeListShown())
    {
        DrawThemeListTop(heroLevel);
        return;
    }
    Draw_Depth(0);
    Draw_FrameShineOff();
    if (heroLevel == 0)
        Draw_Rect(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, BLACK);
    DrawHints(false);
    DrawStatusBar();

    // The item's picture with the text beside it, else its icon.
    const StoreItem *item = g_count > 0 ? Store_Item(g_selected) : NULL;
    bool picture = item != NULL && DrawPreview(true, g_selected);
    int  textX = picture ? PREVIEW_TEXT_X : LIB_TEXT_X, textW = picture ? PREVIEW_TEXT_W : LIB_TEXT_W;
    if (!picture)
    {
        Draw_Depth(DEPTH_SELECTED);
        Draw_IconScaled(GFX_TOP, LIB_ICON_X, LIB_ICON_Y, LIB_ICON, LIB_ICON / 5, item != NULL ? Ui_StoreIcon(g_selected) : g_storeTile.icon,
                        0, NULL, 0);
        Draw_Depth(0);
    }
    int y = Ui_DrawWrappedScaled(GFX_TOP, textX, picture ? PREVIEW_Y : 62, textW, 2 * LINE_H, 2, WHITE,
                                 item != NULL ? item->name : "Store", 2) + 6;
    if (item == NULL)
    {
        if (g_coins >= 0)
        {
            DrawCoin(GFX_TOP, textX, y + 1, true);
            snprintf(text, sizeof(text), "%d Play Coins", g_coins);
            Draw_TextShadow(GFX_TOP, textX + COIN_SIZE + COIN_GAP, y, 1, GOLD, text, 0);
        }
        return;
    }
    const char *needs = Store_Needs(g_selected);
    if (Store_Owned(g_selected))
        Draw_TextShadow(GFX_TOP, textX, y, 1, GREEN, "Owned", 0);
    else if (needs != NULL)
        Draw_TextShadow(GFX_TOP, textX, y, 1, HINT, needs, textW);
    else if (item->price == 0)
        Draw_TextShadow(GFX_TOP, textX, y, 1, GOLD, "Free", 0);
    else
    {
        DrawCoin(GFX_TOP, textX, y + 1, g_coins >= item->price);
        snprintf(text, sizeof(text), "%d Play Coins", item->price);
        Draw_TextShadow(GFX_TOP, textX + COIN_SIZE + COIN_GAP, y, 1, g_coins >= item->price ? GOLD : GREY, text, 0);
    }
    int lines = (PILL_Y - 4 - (y + 24)) / (LINE_H + 3);    // (above the hints)
    Ui_DrawWrapped(GFX_TOP, textX, y + 24, textW, LINE_H + 3, LIGHT, item->description, lines < 5 ? lines : 5);
}

static const ThemeSections SECTIONS_MODERN =
{
    .libraryColumns = GRID_COLS,
    .libraryRows = GRID_ROWS,
    .drawLibraryTop = DrawLibraryTop,
    .drawStoreTop = DrawStoreTop,
    .drawLibraryBottom = DrawLibraryBottom,
    .libraryAt = LibraryAt,
};

static void DrawLoading(void)
{
    Draw_Text(GFX_TOP, MARGIN, MARGIN, 1, WHITE, "Loading...", 0);
}

static bool TopCovers(int heroLevel)
{
    return heroLevel > 0;
}

// The game's art behind everything, in both eyes' images.
static void DrawTopBackground(int heroLevel)
{
    if (heroLevel > 0)
        BENCH_TIME(BENCH_HERO, Draw_Hero(g_heroDim, heroLevel, DEPTH_HERO));
}

static bool DrawIdle(void)
{
    return Draw_FrameShineAgain();
}

// ---- In games (the tracker's banner and list: theme.h ThemeOverlay), laid out as the bottom screen here

static OvColor Ov(Color c)
{
    return (OvColor){ c.r, c.g, c.b, 0 };
}

static void OvSetText(OvText *t, const char *format, int show, int align, int x, int y, Color color, Color complete)
{
    snprintf(t->format, sizeof(t->format), "%s", format);
    t->show = (u8)show, t->align = (u8)align, t->font = OV_FONT_SMALL;
    t->x = (s16)x, t->y = (s16)y;
    t->color = Ov(color), t->complete = Ov(complete);
}

static void OvSetBadge(OvBadge *b, Color text)
{
    b->text = Ov(text);         // a label alone, no badge behind it
}

static void OverlayLayoutModern(OverlayLayout *l)
{
    l->lineH[OV_FONT_SMALL] = LINE_H;
    l->lineH[OV_FONT_LARGE] = 2 * LINE_H;

    OvList *li = &l->list;
    li->top = PROGRESS_H, li->pitch = BOX_H, li->height = BOX_H, li->view = LIST_H;
    li->clipTop = PROGRESS_H, li->clipBottom = PROMPTS_TOP;
    li->iconX = BOX_ICON_X, li->iconY = (BOX_H - ICON_SIZE) / 2, li->iconSize = ICON_SIZE;
    li->nameX = BOX_TEXT_X, li->nameY = 6, li->nameGap = 6;
    li->badgeRight = BOTTOM_WIDTH - MARGIN, li->badgeY = 6, li->badgeGap = 8;
    li->descX = BOX_TEXT_X, li->descY = 24, li->descWidth = BOX_TEXT_W, li->descLineH = LINE_H + 2, li->descLines = 2;
    li->emptyX = MARGIN, li->emptyY = PROGRESS_H + 8, li->emptyAlign = OV_LEFT;
    li->nameOn = Ov(GREEN), li->nameOff = Ov(WHITE), li->descOn = li->descOff = Ov(GREY), li->empty = Ov(WHITE);
    snprintf(li->pointsFormat, sizeof(li->pointsFormat), "%%1 pts");
    OvSetText(&li->texts[0], "%1/%2 unlocked", OV_SHOW_UNLOCKED, OV_LEFT, MARGIN, 5, WHITE, GREEN);
    OvSetText(&li->texts[1], "%1/%2 pts", OV_SHOW_POINTS, OV_RIGHT, BOTTOM_WIDTH - MARGIN, 5, GOLD, GOLD);
    li->bar = (OvBar){ .y = 5 + (LINE_H - BAR_H) / 2 + 1, .h = BAR_H, .radius = BAR_H / 2, .gap = 8, .leftText = 0,
                       .rightText = 1, .track = Ov(DARK), .fill = Ov(GREEN), .full = Ov(GOLD) };
    li->scroll = (OvScroll){ .x = 3, .y = PROGRESS_H + 2, .w = SCROLL_W, .h = LIST_H - 4, .radius = SCROLL_W / 2,
                             .minThumb = 12, .always = 1, .track = Ov(DARK), .thumb = Ov(SCROLLBAR) };

    OvDetails *d = &l->details;
    const int textX = DETAIL_MARGIN + ICON_SIZE + 10;
    d->iconX = DETAIL_MARGIN, d->iconY = DETAIL_MARGIN;
    d->statusX = textX, d->statusY = DETAIL_MARGIN + 4;
    d->missableRight = BOTTOM_WIDTH - DETAIL_MARGIN, d->missableY = DETAIL_MARGIN + 22, d->badgeGap = 8;
    d->pointsX = textX, d->pointsY = DETAIL_MARGIN + 22;
    d->nameX = DETAIL_MARGIN, d->nameY = DETAIL_MARGIN + ICON_SIZE + 10, d->nameWidth = BOTTOM_WIDTH - 2 * DETAIL_MARGIN;
    d->nameLineH = DETAIL_NAME_LINE, d->nameLines = 3;
    d->descGap = 4, d->descLineH = DETAIL_LINE, d->partLines = DETAIL_PART_LINES, d->partsGap = 6;
    d->bottom = PROMPT_Y - 4;
    d->nameOn = Ov(GREEN), d->nameOff = Ov(WHITE), d->desc = Ov(LIGHT), d->pointsOn = Ov(GOLD), d->pointsOff = Ov(GREY);
    d->partsHeading = Ov(WHITE), d->partDone = Ov(GREEN), d->partOpen = Ov(GREY), d->measured = Ov(WHITE);
    snprintf(d->pointsFormat, sizeof(d->pointsFormat), "%%1 pts");
    OvSetText(&d->texts[0], "%1 of %2", OV_SHOW_POSITION, OV_RIGHT, BOTTOM_WIDTH - DETAIL_MARGIN, DETAIL_MARGIN + 4, GREY, GREY);

    l->blocked = (OvBlocked){ .iconY = 52, .titleY = 114, .textY = 137, .width = BOTTOM_WIDTH - 2 * DETAIL_MARGIN,
                              .lineH = DETAIL_LINE, .gap = 6, .title = Ov(GOLD), .text = Ov(LIGHT) };
    l->banner = (OvBanner){ .titleX = 8, .titleY = 3, .textX = 8, .textY = 15, .right = BOTTOM_WIDTH - 8, .gap = 6,
                            .title = Ov(GOLD), .text = Ov(WHITE), .rightText = Ov(WHITE) };

    OvSetBadge(&l->badges[OV_BADGE_POINTS], GOLD);
    OvSetBadge(&l->badges[OV_BADGE_POINTS_LOCKED], GREY);
    OvSetBadge(&l->badges[OV_BADGE_PROGRESS], GOLD);
    OvSetBadge(&l->badges[OV_BADGE_MISSABLE], MISSABLE);
    OvSetBadge(&l->badges[OV_BADGE_MISSABLE_DONE], GREY);
    OvSetBadge(&l->badges[OV_BADGE_UNLOCKED], GREEN);
    OvSetBadge(&l->badges[OV_BADGE_LOCKED], GREY);
}

static void OverlayDrawModern(int piece, int arg, int x, int y, int w, int under)
{
    (void)x, (void)w, (void)under;
    switch (piece)
    {
        case OVERLAY_PIECE_LIST:
        case OVERLAY_PIECE_DETAILS:
        case OVERLAY_PIECE_BLOCKED:
            Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, PROGRESS_H, BG_TOP);
            Draw_Gradient(GFX_BOTTOM, PROGRESS_H, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
            DrawPrompts();
            break;
        case OVERLAY_PIECE_ROW:
            if (arg)
                Draw_RoundRing(GFX_BOTTOM, SELECT_X, y, SELECT_W, BOX_H, SELECT_RADIUS, SELECT_LINE, WHITE, 16);
            break;
        case OVERLAY_PIECE_BANNER:      // the tracker's own banner: a dark band, a gold line under it
            Draw_Darken(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, OVERLAY_BANNER_H - 1, 0, 166);
            Draw_Rect(GFX_BOTTOM, 0, OVERLAY_BANNER_H - 1, BOTTOM_WIDTH, 1, GOLD);
            break;
        default:                        // badges: their labels alone
            break;
    }
}

static const ThemeOverlay OVERLAY_MODERN = { OverlayLayoutModern, OverlayDrawModern };

static void TellOverlay(void)
{
    Theme_SetOverlay(&THEME_MODERN, &OVERLAY_MODERN);
    Theme_SetSections(&THEME_MODERN, &SECTIONS_MODERN);
}

const Theme THEME_MODERN =
{
    .id = "modern",
    .name = "Modern",
    .description = "Dark, with each game's art behind a row of its icons.",
    .font = DRAW_FONT_INTER,
    .listTop = PROGRESS_H,
    .listHeight = LIST_H,
    .boxHeight = BOX_H,
    .tabWidth = PROMPT_W,
    .tabTop = PROMPTS_TOP,
    .minPositions = ROW_POSITIONS,
    .gameList = true,
    .fadeTop = BG_TOP_RGB,
    .fadeBottom = BG_BOTTOM_RGB,
    .drawLoading = DrawLoading,
    .reset = Reset,
    .animate = AnimateRow,
    .topCovers = TopCovers,
    .drawTopBackground = DrawTopBackground,
    .drawTop = DrawTop,
    .drawPopup = DrawPopup,
    .drawBottom = DrawBottom,
    .drawIdle = DrawIdle,
    .topChanged = TopChanged,
    .drawShareTop = DrawShareTop,
    .drawShareBottom = DrawShareBottom,
    .drawSettingsTop = NULL,            // the usual top screen
    .drawSettingsBottom = DrawSettingsBottom,
};
