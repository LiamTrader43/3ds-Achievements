// The "stickerstar" theme: Paper Mario: Sticker Star's museum and sticker album, made from the
// game's own textures (assets.c, made by make_assets.py).
//
// Top: the museum wall under its crown molding (the status bar), the game's name on a gold
// nameplate, its icon in a museum frame, its stats on a cork board, the latest unlocks on yellow
// boxes. Bottom: the sticker album. A game's achievements are yellow boxes (unlocked) or white
// paper (locked); the settings are the title screen's save-file cards.
//
// Home, Library and Store are the album's tabs along the bottom. Home is an album page with the
// games played last as stickers and an All sticker; the Library a page of smaller stickers with a
// search field and the sort on a sticky tab; the Store cards of the shop's paper on its wallpaper.
// The button hints are the album's dark strips along the top.
//
// Text that changes (names, descriptions) is in the app's font; labels that never change are in
// the game's, drawn into the pictures.
//
// An add-on (theme_api.h): built on its own into stickerstar.theme.
#include "theme.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "share.h"
#include "share_image.h"
#include "ui.h"
#include "update.h"

#include "assets.h"
#include "ss_draw.h"

#define THEME_MODULE_API    11      // app 2.7.0 and newer; what came later is asked for (HasApi)
#include "theme_module.h"           // after every other header

extern const Theme THEME_STICKERSTAR;

// The app has what theme API version added.
static bool HasApi(int version, size_t size)
{
    return (int)theme_api->version >= version && theme_api->size >= size;
}

// How long a game has been played ("12 h 30 min"): theme API 13. "" if it isn't known.
static void PlayTime(int game, char *out, size_t size)
{
    out[0] = '\0';
    if (HasApi(13, THEME_API_SIZE_13))
        theme_api->Ui_PlayTime(game, out, size);
}

static const Color INK = { 74, 44, 20 };            // dark brown text
static const Color PLATE_INK = { 70, 44, 6 };       // on the gold nameplate
static const Color CREAM = { 246, 232, 196 };       // on the molding and the wall
static const Color SOFT = { 120, 104, 88 };         // descriptions, locked things
static const Color GOLD = { 176, 112, 10 };         // points
static const Color STRIP_GOLD = { 255, 214, 120 };  // numbers on the dark strips
static const Color UNLOCKED = { 36, 120, 50 };      // an unlocked achievement's name
static const Color MISSABLE = { 196, 44, 36 };
static const Color ON = { 40, 140, 60 };
static const Color OFF = { 190, 50, 40 };
static const Color GREY_TAG = { 130, 118, 104 };
static const Color WHITE = { 255, 255, 255 };
static const Color TRACKER_ON = { 120, 220, 90 };
static const Color TRACKER_OFF = { 170, 160, 150 };
static const Color BAR_END = { 196, 110, 30 };      // the end of a bar's fill
static const Color SLOT = { 170, 180, 192 };        // an empty sticker spot
static const Color STICKER_GOLD = { 236, 176, 40 }; // a finished game's sticker
static const Color STICKER_GOLD_IN = { 255, 238, 176 };
static const Color ALL_BLUE = { 110, 130, 170 };    // the All sticker's little stickers
static const Color BAR_TRACK_C = { 176, 184, 196 }; // the Library's bars
static const Color BAR_FILL_C = { 232, 150, 40 };
static const Color QR_DARK = { 40, 30, 20 };

#define PAGE_RGB    { 236, 230, 212 }

// ---- Top screen
#define PLATE_Y         31
#define ICON_X          34          // the frame's window
#define ICON_Y          72
#define ICON_SHOWN      86
#define BOARD_L         167         // the board's rows: from here
#define BOARD_R         367         // to here
#define BOARD_ROW1      71
#define BOARD_ROW2      114
#define RECENT_X        154
#define RECENT_Y        184

// ---- Bottom screen
#define STRIP_H         17
#define ALBUM_X         34          // the first sticker
#define ALBUM_Y         52
#define ALBUM_DX        66
#define ALBUM_DY        78
#define STICKER         54          // (6 more than an icon, which then shows at its own size)
#define ALBUM_PER_PAGE  8
#define LIST_CLIP0      20          // the list's panel
#define LIST_CLIP1      216
#define LIST_TOP        24          // its first box, unscrolled. The app finds taps with these three, so
#define LIST_PITCH      48          // the achievements, the settings and the store's items are all here.
#define LIST_ROWS       4
#define BOX_X           19
#define BOX_W           266
#define BOX_H           46
#define SCROLL_X        290
#define STORE_CLIP1     216         // the store's items stop above the tabs
#define STORE_SHOWN     184         // how much of them shows above the raised tab (ThemeTaps.storeListHeight)
#define LIB_PANEL_X     20          // the Library's lattice
#define LIB_PANEL_Y     48
#define LIB_PANEL_W     280
#define LIB_PANEL_H     160
#define LIB_FIELD_X     20          // its search field
#define LIB_FIELD_Y     22
#define LIB_FIELD_W     186
#define LIB_FIELD_H     20
#define LIB_COLS        5
#define LIB_ROWS        3
#define LIB_STICKER     38
#define LIB_CELL        52
#define LIB_GRID_X      (LIB_PANEL_X + 14)
#define LIB_GRID_Y      (LIB_PANEL_Y + 6)
#define SORT_TOP        46          // the sort and filter sheet's first cards
#define SORT_W          128
#define SORT_H          22
#define SORT_PITCH      25
#define SORT_COL_X(c)   (28 + (c) * 136)

// ---- Pieces

static void CentredText(gfxScreen_t screen, int y, Color color, const char *text)
{
    Draw_Text(screen, (Draw_Width(screen) - Draw_TextWidth(text, 1)) / 2, y, 1, color, text, 0);
}

// Text in the board's numbers ("65/91"): width, and drawn ending at right.
static const Picture *Digit(char c)
{
    static const Picture *const digits[10] = { &DIGIT_0, &DIGIT_1, &DIGIT_2, &DIGIT_3, &DIGIT_4,
                                               &DIGIT_5, &DIGIT_6, &DIGIT_7, &DIGIT_8, &DIGIT_9 };
    return c == '/' ? &DIGIT_SLASH : c >= '0' && c <= '9' ? digits[c - '0'] : NULL;
}

static void DrawNumbers(gfxScreen_t screen, int right, int y, const char *text)
{
    int w = 4;
    for (const char *c = text; *c; c++)
        if (Digit(*c))
            w += Digit(*c)->w - 2;
    int x = right - w + 2;
    for (const char *c = text; *c; c++)
        if (Digit(*c))
        {
            Ss_Sprite(screen, Digit(*c), x, y);
            x += Digit(*c)->w - 2;
        }
}

// The shop's price numbers after a Play Coin, centred on cx.
// A word on the price tag instead of a price (Owned, Free, Locked).
static int TagWord(const char *word)
{
    return Draw_TextWidth(word, 1) + 14;
}

static void DrawTagWord(int cx, int y, const char *word, Color color)
{
    int w = TagWord(word);
    Ss_Stretch(GFX_BOTTOM, &PTAG, cx - w / 2, y, w, 5);
    Draw_Text(GFX_BOTTOM, cx - w / 2 + 7, y + 2, 1, color, word, 0);
}

static void DrawPrice(int cx, int y, int price, bool owned)
{
    static const Picture *const digits[10] = { &PRICE_0, &PRICE_1, &PRICE_2, &PRICE_3, &PRICE_4,
                                               &PRICE_5, &PRICE_6, &PRICE_7, &PRICE_8, &PRICE_9 };
    char text[12];
    if (owned || price == 0)
    {
        DrawTagWord(cx, y, owned ? "Owned" : "Free", UNLOCKED);
        return;
    }
    snprintf(text, sizeof(text), "%d", price);
    int w = 6 + PLAYCOIN.w + 3 + 5;
    for (const char *c = text; *c; c++)
        w += digits[*c - '0']->w + 1;
    int x = cx - w / 2;
    Ss_Stretch(GFX_BOTTOM, &PTAG, x, y, w, 5);
    x += 6;
    Ss_Sprite(GFX_BOTTOM, &PLAYCOIN, x, y + 2);
    x += PLAYCOIN.w + 3;
    for (const char *c = text; *c; c++)
    {
        Ss_Sprite(GFX_BOTTOM, digits[*c - '0'], x, y + 2);
        x += digits[*c - '0']->w + 1;
    }
}

// A bar on the board: the track, then its fill as far as done/total goes.
static void DrawBar(int x, int y, int done, int total)
{
    Ss_Sprite(GFX_TOP, &BAR_TRACK, x, y);
    if (total <= 0 || done <= 0)
        return;
    int fill = BAR_FULL.w * (done > total ? total : done) / total;
    if (fill < 3)
        fill = 3;
    Ss_SpritePart(GFX_TOP, &BAR_FULL, 0, fill, x, y);
    if (fill < BAR_FULL.w)
        Draw_Rect(GFX_TOP, x + fill - 1, y + 1, 1, 8, BAR_END);
}

// A small rounded label in a colour (Missable, Unlocked). Returns its width.
static int DrawTag(gfxScreen_t screen, int x, int y, const char *text, Color fill)
{
    int w = Draw_TextWidth(text, 1) + 10;
    Draw_RoundRect(screen, x, y, w, 15, 3, fill);
    Draw_Text(screen, x + 5, y + 1, 1, WHITE, text, 0);
    return w;
}

// The red album brackets around a box: big (stickers) or small (rows, cards, shelf items).
static void DrawBrackets(gfxScreen_t screen, int x, int y, int w, int h, bool big)
{
    if (big)
    {
        Ss_Sprite(screen, &BRK_TL, x - 6, y - 6);
        Ss_Sprite(screen, &BRK_TR, x + w - 9, y - 6);
        Ss_Sprite(screen, &BRK_BL, x - 6, y + h - 10);
        Ss_Sprite(screen, &BRK_BR, x + w - 9, y + h - 12);
    }
    else
    {
        Ss_Sprite(screen, &BRKS_TL, x - 4, y - 4);
        Ss_Sprite(screen, &BRKS_TR, x + w - 10, y - 4);
        Ss_Sprite(screen, &BRKS_BL, x - 4, y + h - 11);
        Ss_Sprite(screen, &BRKS_BR, x + w - 10, y + h - 13);
    }
}

static const Color POPUP_INK = { 40, 44, 90 }, POPUP_SOFT = { 90, 94, 130 };

// The game's window for its own system messages, w x h at x, y. Its picture (with 5 pixels of shadow
// round it) is as big as it can get: its corners from there, with as much between them as fits.
static void DrawWindow(gfxScreen_t screen, int x, int y, int w, int h)
{
    const int cap = 30, fromRight = POPUP.w - cap - 5;
    for (int k = 0; k < 2; k++)
    {
        int top = k ? y + h + 5 - POPUP.h : y - 5;
        Ss_Clip(k ? y + h - cap : 0, k ? SCREEN_HEIGHT : y + h - cap);
        Ss_SpritePart(screen, &POPUP, 0, w - cap + 5, x - 5, top);
        Ss_SpritePart(screen, &POPUP, fromRight, cap + 5, x + w - cap, top);
    }
    Ss_Clip(0, SCREEN_HEIGHT);
}

// A message on the bottom screen in that window, centred on row cy: a title, and up to 5 lines about it.
static void DrawMessage(int cy, const char *title, const char *about)
{
    const int w = 276, x = (BOTTOM_WIDTH - w) / 2, room = w - 44;
    int lines = 0;
    for (const char *c = about; *c != '\0' && lines < 5; lines++)       // (as Ui_DrawWrapped breaks it)
    {
        int n = Draw_TextFit(c, 1, room), k = n;
        if (c[n] != '\0')
            while (k > 0 && c[k] != ' ')
                k--;
        for (c += k > 0 ? k : n > 0 ? n : 1; *c == ' ';)
            c++;
    }
    int h = 48 + (lines > 0 ? 8 + 15 * lines : 0), y = cy - h / 2;
    DrawWindow(GFX_BOTTOM, x, y, w, h);
    CentredText(GFX_BOTTOM, y + 17, POPUP_INK, title);
    if (lines == 0)
        return;
    Draw_Rect(GFX_BOTTOM, x + 22, y + 34, room, 1, (Color){ 150, 170, 225 });
    if (lines == 1)
        CentredText(GFX_BOTTOM, y + 40, POPUP_SOFT, about);
    else
        Ui_DrawWrapped(GFX_BOTTOM, x + 22, y + 40, room, 15, POPUP_SOFT, about, 5);
}

// ---- The dark strips along the bottom screen's top: the button hints (g_tabs) at the sides,
// something about what's shown in the middle.

static const Picture *ButtonPicture(const char *button)
{
    if (strcmp(button, "A") == 0) return &BTN_A;
    if (strcmp(button, "B") == 0) return &BTN_B;
    if (strcmp(button, "X") == 0) return &BTN_X;
    if (strcmp(button, "Y") == 0) return &BTN_Y;
    if (strcmp(button, "START") == 0) return &BTN_START;
    return NULL;
}

// A hint's strip: how wide it is, drawn with its left edge at x if draw.
static int Hint(const UiTab *t, int x, bool draw)
{
    const Picture *b = ButtonPicture(t->button);
    int bw = b ? b->w : Draw_TextWidth(t->button, 1) + 6;
    int w = 6 + bw + 4 + Draw_TextWidth(t->label, 1) + 8;
    if (!draw)
        return w;
    Ss_Stretch(GFX_BOTTOM, &STRIP, x, 0, w, 8);
    if (b)
        Ss_Sprite(GFX_BOTTOM, b, x + 6, (STRIP_H - b->h) / 2);
    else
    {
        Draw_RoundRect(GFX_BOTTOM, x + 6, 2, bw, 13, 4, CREAM);
        Draw_Text(GFX_BOTTOM, x + 9, 2, 1, INK, t->button, 0);
    }
    Draw_Text(GFX_BOTTOM, x + 6 + bw + 4, 2, 1, g_tabPressed >= 0 && t == &g_tabs[g_tabPressed] ? STRIP_GOLD : WHITE,
              t->label, 0);
    return w;
}

// While choosing a game the app has no left hint, but START leaves the app: say so.
static const UiTab EXIT_HINT = { KEY_START, "START", "Exit" };

// Both hints, then the middle strip: centred on the screen (moved over if a hint is in the way),
// name (cut to fit) then value in gold, or a coin and value (coin != NULL).
static void DrawStrips(const char *name, const char *value, const Picture *coin)
{
    int left = 6, right = BOTTOM_WIDTH - 6;
    const UiTab *l = g_tabs[TAB_LEFT].key != 0 ? &g_tabs[TAB_LEFT] : g_picking ? &EXIT_HINT : NULL;
    if (l)
        left += Hint(l, left, true) + 4;
    if (g_tabs[TAB_RIGHT].key != 0)
    {
        int w = Hint(&g_tabs[TAB_RIGHT], 0, false);
        right -= w;
        Hint(&g_tabs[TAB_RIGHT], right, true);
        right -= 4;
    }
    int room = right - left;
    int vw = value ? Draw_TextWidth(value, 1) : 0, cw = coin ? coin->w + 3 : 0;
    int nameRoom = room - 14 - vw - cw - (name && value ? 8 : 0);
    char shown[64] = "";
    if (name)
        Ui_Ellipsize(shown, sizeof(shown), name, nameRoom);
    int nw = shown[0] ? Draw_TextWidth(shown, 1) : 0;
    int w = 7 + nw + (nw && (vw || cw) ? 8 : 0) + cw + vw + 7;
    if (nw + vw + cw == 0 || w > room)
        return;
    int x = (BOTTOM_WIDTH - w) / 2;
    x = x < left ? left : x + w > right ? right - w : x;
    Ss_Stretch(GFX_BOTTOM, &STRIP, x, 0, w, 8);
    x += 7;
    if (nw)
    {
        Draw_Text(GFX_BOTTOM, x, 2, 1, WHITE, shown, 0);
        x += nw + (vw || cw ? 8 : 0);
    }
    if (coin)
    {
        Ss_Sprite(GFX_BOTTOM, coin, x, 2);
        x += cw;
    }
    if (value)
        Draw_Text(GFX_BOTTOM, x, 2, 1, STRIP_GOLD, value, 0);
}

// The hint whose strip is at x, y (ThemeTaps.tabAt, theme API 14): TAB_LEFT, TAB_RIGHT or -1. The
// strips are where DrawStrips puts them, a little more forgiving round their edges. (START's hint
// while choosing isn't a g_tabs entry, so it isn't tapped.)
#define HINT_TAP_BOTTOM (STRIP_H + 3)
static int HintAt(int x, int y)
{
    if (y < 0 || y >= HINT_TAP_BOTTOM)
        return -1;
    if (g_tabs[TAB_LEFT].key != 0 && x < 6 + Hint(&g_tabs[TAB_LEFT], 0, false) + 3)
        return TAB_LEFT;
    if (g_tabs[TAB_RIGHT].key != 0 && x >= BOTTOM_WIDTH - 6 - Hint(&g_tabs[TAB_RIGHT], 0, false) - 3)
        return TAB_RIGHT;
    return -1;
}

// ---- Status bar: on the molding, the tracker, the date and time, the battery

static int    s_battery = -1;
static bool   s_charging;
static time_t s_clockMinute;

static void DrawStatusBar(void)
{
    Draw_RoundRect(GFX_TOP, 7, 5, 7, 7, 3, g_trackerRunning ? TRACKER_ON : TRACKER_OFF);
    Draw_Text(GFX_TOP, 18, 2, 1, CREAM, g_trackerRunning ? "Tracker on" : "Tracker off", 0);

    s_battery = Ui_Battery(&s_charging);
    const int bx = TOP_WIDTH - 23, by = 4;
    Draw_Rect(GFX_TOP, bx, by, 16, 9, CREAM);
    Draw_Rect(GFX_TOP, bx + 1, by + 1, 14, 7, (Color){ 120, 70, 30 });
    Draw_Rect(GFX_TOP, bx + 16, by + 2, 2, 5, CREAM);
    if (s_battery > 0)
        Draw_Rect(GFX_TOP, bx + 2, by + 2, 12 * s_battery / 5, 5, s_charging || s_battery > 1 ? TRACKER_ON : OFF);

    time_t now = time(NULL);
    struct tm *t = gmtime(&now);    // the 3DS's clock is already local time
    char clock[32];
    strftime(clock, sizeof(clock), "%a %b %d   %H:%M", t);
    Draw_Text(GFX_TOP, bx - 8 - Draw_TextWidth(clock, 1), 2, 1, CREAM, clock, 0);
    s_clockMinute = now / 60;
}

static bool TopChanged(void)
{
    int battery = s_battery;
    bool charging = s_charging;
    s_battery = Ui_Battery(&s_charging);
    return time(NULL) / 60 != s_clockMinute || battery != s_battery || charging != s_charging;
}

// ---- Top screen

// The name on the gold nameplate, the plate as wide as the name.
static void DrawPlate(const char *title)
{
    char shown[72];
    Ui_Ellipsize(shown, sizeof(shown), title, 340);
    int tw = Draw_TextWidth(shown, 1), pw = tw + 30;
    // (The plate's picture has 4 pixels of room for its shadow all round.)
    Ss_Stretch(GFX_TOP, &PLATE, (TOP_WIDTH - pw) / 2 - 4, PLATE_Y - 4, pw + 8, 11);
    Draw_Text(GFX_TOP, (TOP_WIDTH - tw) / 2, PLATE_Y + 5, 1, PLATE_INK, shown, 0);
}

// An icon in the museum frame (the background has the frame with empty paper in it; the icon
// goes on top, inside the frame's window). Without an icon, the game's name on the paper.
static void DrawFramed(const Game *g)
{
    if (g->hasIcon)
        Draw_IconScaled(GFX_TOP, ICON_X, ICON_Y, ICON_SHOWN, 0, g->icon, 0, NULL, 0);
    else
        Ui_DrawWrapped(GFX_TOP, ICON_X + 6, ICON_Y + 8, ICON_SHOWN - 12, LINE_H + 2, INK, g->title, 5);
}

// A row of the board: its label on a sticky tab, its numbers, and a bar (unless total < 0).
static void DrawBoardRow(int y, const Picture *label, const char *numbers, int done, int total)
{
    Ss_Sprite(GFX_TOP, label, BOARD_L - 2 - 4, y - 4);
    DrawNumbers(GFX_TOP, BOARD_R + 2, y, numbers);
    if (total >= 0)
        DrawBar(BOARD_L, y + 20, done, total);
}

static const Color NOTE_INK = { 250, 238, 210 };    // a line on the wall under the board

// Under the board: how long the game has been played, its latest unlocks.
static void DrawRecent(int game)
{
    char text[80], points[16];
    PlayTime(game, text, sizeof(text));
    if (text[0] != '\0')
    {
        int x = RECENT_X + 220 - Draw_TextWidth(text, 1);
        Draw_Text(GFX_TOP, x, RECENT_Y - 16, 1, NOTE_INK, text, 0);
        Ss_Sprite(GFX_TOP, &CLOCK, x - CLOCK.w - 4, RECENT_Y - 16);
    }
    if (g_recentCount > 0)
        Ss_Sprite(GFX_TOP, &LBL_RECENT, RECENT_X + 2, RECENT_Y - 15);
    for (int k = 0; k < g_recentCount && k < 2; k++)
    {
        int i = g_recent[k], y = RECENT_Y + 21 * k;
        Ss_Sprite(GFX_TOP, &YBOX, RECENT_X, y);
        Draw_TrophyScaled(GFX_TOP, RECENT_X + 4, y + 1, 17, Ui_AchievementIcon(i, true));
        snprintf(points, sizeof(points), "%u pts", g_points[i]);
        int pw = Draw_TextWidth(points, 1);
        Draw_Text(GFX_TOP, RECENT_X + 220 - pw, y + 3, 1, GOLD, points, 0);
        Ui_Ellipsize(text, sizeof(text), g_names[i], 220 - pw - 8 - 24);
        Draw_Text(GFX_TOP, RECENT_X + 24, y + 3, 1, INK, text, 0);
    }
}

// The wall: the status bar, the version.
static void DrawTopBase(void)
{
    char text[32];
    Draw_Depth(0);
    Ss_Background(GFX_TOP, &BG_TOP);
    DrawStatusBar();
    snprintf(text, sizeof(text), "Ver. %s", Update_AppVersion());
    Draw_Text(GFX_TOP, 40, 221, 1, CREAM, text, 0);
}

// A line on the wall under the board, where "Recently unlocked" goes.
static void DrawWallNote(const char *text)
{
    Draw_Text(GFX_TOP, RECENT_X + 4, RECENT_Y - 16, 1, NOTE_INK, text, 0);
}

// A game on the nameplate, in the frame, and its achievements and points on the board.
static void DrawGameBoard(const Game *g)
{
    char text[32];
    DrawPlate(g->title);
    DrawFramed(g);
    snprintf(text, sizeof(text), "%d/%d", g->unlocked, g->total);
    DrawBoardRow(BOARD_ROW1, &LBL_ACH, text, g->unlocked, g->total);
    snprintf(text, sizeof(text), "%d/%d", g->earned, g->points);
    DrawBoardRow(BOARD_ROW2, &LBL_POINTS, text, g->earned, g->points);
}

// The store as a whole: its bag, the Play Coins to spend and how many of its items are owned.
static void DrawStoreBoard(void)
{
    char text[32];
    int  count = Store_Count();
    DrawPlate("Store");
    DrawFramed(&g_storeTile);
    snprintf(text, sizeof(text), "%d", g_coins > 0 ? g_coins : 0);
    DrawBoardRow(BOARD_ROW1, &LBL_COINS, text, 0, -1);
    snprintf(text, sizeof(text), "%d/%d", Store_OwnedCount(), count);
    DrawBoardRow(BOARD_ROW2, &LBL_BOUGHT, text, Store_OwnedCount(), count);
}

// Home's All: every game added up, the first few games' icons together in the frame.
static void DrawAllTop(void)
{
    UiTotals t;
    char     text[48];
    Ui_Totals(&t);
    DrawPlate("All games");
    for (int i = 0, k = 0; i < g_gameCount && k < 9; i++)
        if (g_games[i].hasIcon)
        {
            Draw_IconScaled(GFX_TOP, ICON_X + 1 + (k % 3) * 29, ICON_Y + 1 + (k / 3) * 29, 26, 3, g_games[i].icon, 0, NULL, 0);
            k++;
        }
    snprintf(text, sizeof(text), "%d/%d", t.unlocked, t.total);
    DrawBoardRow(BOARD_ROW1, &LBL_ACH, text, t.unlocked, t.total);
    snprintf(text, sizeof(text), "%d/%d", t.earned, t.points);
    DrawBoardRow(BOARD_ROW2, &LBL_POINTS, text, t.earned, t.points);
    snprintf(text, sizeof(text), "Games complete: %d of %d", t.complete, g_gameCount);
    DrawWallNote(text);
}

static void DrawTop(int selected, int heroLevel)
{
    (void)heroLevel;
    DrawTopBase();
    if (g_gameCount == 0)
    {
        DrawPlate("3DS Achievements");
        Ui_DrawWrapped(GFX_TOP, BOARD_L, BOARD_ROW1, BOARD_R - BOARD_L, LINE_H + 3, INK,
                       "No games with achievements found. Definitions go in /achievements/games/<TitleID>/.", 5);
        return;
    }
    if (Ui_IsAll(selected))
        DrawAllTop();
    else if (selected < g_gameCount)       // (not an empty spot past the last game)
    {
        DrawGameBoard(&g_games[selected]);
        DrawRecent(selected);
    }
}

// ---- Bottom screen: the album page of games (while choosing)

static int AlbumPage(int position)
{
    return position / ALBUM_PER_PAGE;
}

// The position at x, y on the bottom screen with position game highlighted, or -1.
static int PickAt(int game, int x, int y)
{
    int first = AlbumPage(game) * ALBUM_PER_PAGE;
    for (int k = 0; k < ALBUM_PER_PAGE; k++)
    {
        int sx = ALBUM_X + (k % 4) * ALBUM_DX, sy = ALBUM_Y + (k / 4) * ALBUM_DY;
        if (x >= sx - 4 && x < sx + STICKER + 4 && y >= sy - 4 && y < sy + STICKER + 4)
            return first + k < Ui_RowPositions() ? first + k : -1;
    }
    return -1;
}

// A sticker size pixels across: a game's icon (or the store's bag) on white with a soft shadow,
// on gold with a star when every achievement is unlocked.
static void DrawSticker(const Game *g, int x, int y, int size)
{
    bool done = g->total > 0 && g->unlocked >= g->total;
    int  r = size >= 44 ? 6 : 5;
    Draw_Darken(GFX_BOTTOM, x - 1, y + 2, size, size, r, 70);
    Draw_RoundRect(GFX_BOTTOM, x, y, size, size, r, done ? STICKER_GOLD : WHITE);
    if (done)
        Draw_RoundRect(GFX_BOTTOM, x + 2, y + 2, size - 4, size - 4, r - 1, STICKER_GOLD_IN);
    if (g->hasIcon)
        Draw_IconScaled(GFX_BOTTOM, x + 3, y + 3, size - 6, 4, g->icon, 0, NULL, 0);
    else
    {
        // No icon: its initials on grey.
        char initials[3] = { 0 };
        int  n = 0;
        for (const char *c = g->title; *c != '\0' && n < 2; c++)
            if ((c == g->title || c[-1] == ' ') && ((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9')))
                initials[n++] = *c;
        Draw_RoundRect(GFX_BOTTOM, x + 3, y + 3, size - 6, size - 6, 4, SLOT);
        const char *shown = n > 0 ? initials : "?";
        Draw_Text(GFX_BOTTOM, x + (size - Draw_TextWidth(shown, 1)) / 2, y + (size - LINE_H) / 2, 1, WHITE, shown, 0);
    }
    if (done)
        Ss_Sprite(GFX_BOTTOM, &STAR, x + size - STAR.w + 4, y - 4);
}

// Home's All sticker: a little album page of stickers, and how many games there are.
static void DrawAllSticker(int x, int y)
{
    char text[16];
    Draw_Darken(GFX_BOTTOM, x - 1, y + 2, STICKER, STICKER, 6, 70);
    Draw_RoundRect(GFX_BOTTOM, x, y, STICKER, STICKER, 6, WHITE);
    for (int k = 0; k < 9; k++)
        Draw_RoundRect(GFX_BOTTOM, x + (STICKER - 30) / 2 + (k % 3) * 11, y + (STICKER - 38) / 2 + (k / 3) * 9, 8, 6, 2, ALL_BLUE);
    snprintf(text, sizeof(text), "All %d", g_gameCount);
    Draw_Text(GFX_BOTTOM, x + (STICKER - Draw_TextWidth(text, 1)) / 2, y + STICKER - 17, 1, INK, text, 0);
}

// The album's tabs along the bottom: Home, Library and Store, the one shown raised, between
// L and R.
static const Picture *const TAB_OFF[SECTION_COUNT] = { &TAB_HOME_OFF, &TAB_LIBRARY_OFF, &TAB_STORE_OFF };
static const Picture *const TAB_ON[SECTION_COUNT] = { &TAB_HOME_ON, &TAB_LIBRARY_ON, &TAB_STORE_ON };
#define TAG_Y       (SCREEN_HEIGHT - 18)

// Where the tabs go with section active raised: each tab's picture's left edge, and the L and R tags'.
// (Each picture has 4 pixels round it for its shadow; the tabs are 4 apart.)
static void TabsLayout(int active, int xs[SECTION_COUNT], int *tagL, int *tagR)
{
    int total = 0;
    for (int k = 0; k < SECTION_COUNT; k++)
        total += (k == active ? TAB_ON[k] : TAB_OFF[k])->w - 4;
    total += TAG_L.w + 6 + 2 + TAG_R.w;
    int x = (BOTTOM_WIDTH - total) / 2;
    *tagL = x;
    x += TAG_L.w + 6 - 4;
    for (int k = 0; k < SECTION_COUNT; k++)
    {
        xs[k] = x;
        x += (k == active ? TAB_ON[k] : TAB_OFF[k])->w - 4;
    }
    *tagR = x + 4 + 2;
}

static void DrawTabs(int active)
{
    int xs[SECTION_COUNT], tagL, tagR;
    TabsLayout(active, xs, &tagL, &tagR);
    Ss_Sprite(GFX_BOTTOM, &TAG_L, tagL, TAG_Y);
    Ss_Sprite(GFX_BOTTOM, &TAG_R, tagR, TAG_Y);
    for (int k = 0; k < SECTION_COUNT; k++)        // the raised one last, over its neighbours
        if (k != active)
            Ss_Sprite(GFX_BOTTOM, TAB_OFF[k], xs[k], SCREEN_HEIGHT - TAB_OFF[k]->h);
    Ss_Sprite(GFX_BOTTOM, TAB_ON[active], xs[active], SCREEN_HEIGHT + 3 - TAB_ON[active]->h);
}

// The section whose tab is at x, y (ThemeTaps.sectionAt, theme API 14), or -1: a tab, or the L and R
// tags (the section before and after the one shown), as DrawTabs puts them for g_section. The app
// asks only while the tabs are shown.
#define TAB_TAP_TOP (SCREEN_HEIGHT - 31)    // the raised tab's top edge, give or take
static int SectionAt(int x, int y)
{
    int xs[SECTION_COUNT], tagL, tagR;
    if (y < TAB_TAP_TOP || y >= SCREEN_HEIGHT || g_section < 0 || g_section >= SECTION_COUNT)
        return -1;
    TabsLayout(g_section, xs, &tagL, &tagR);
    if (x >= tagL - 4 && x < tagL + TAG_L.w + 3)
        return g_section > 0 ? g_section - 1 : -1;
    if (x >= tagR - 3 && x < tagR + TAG_R.w + 4)
        return g_section < SECTION_COUNT - 1 ? g_section + 1 : -1;
    // The raised one first: it's drawn over its neighbours.
    const Picture *on = TAB_ON[g_section];
    if (x >= xs[g_section] + 4 && x < xs[g_section] + on->w - 4)
        return g_section;
    for (int k = 0; k < SECTION_COUNT; k++)
        if (k != g_section && y >= SCREEN_HEIGHT - TAB_OFF[k]->h && x >= xs[k] + 2 && x < xs[k] + TAB_OFF[k]->w - 2)
            return k;
    return -1;
}

static void DrawAlbum(int game)
{
    char text[32];
    int  count = Ui_RowPositions(), page = AlbumPage(game);

    Ss_Background(GFX_BOTTOM, &BG_ALBUM);
    for (int k = 0; k < ALBUM_PER_PAGE; k++)
    {
        int p = page * ALBUM_PER_PAGE + k;
        int x = ALBUM_X + (k % 4) * ALBUM_DX, y = ALBUM_Y + (k / 4) * ALBUM_DY;
        if (g_gameCount > 0 && p < count && Ui_IsAll(p))
            DrawAllSticker(x, y);
        else if (p >= count || p >= g_gameCount)
            Draw_RoundRing(GFX_BOTTOM, x, y, STICKER, STICKER, 6, 1, SLOT, 16);
        else
            DrawSticker(&g_games[p], x, y, STICKER);
    }
    if (g_gameCount > 0 && game >= page * ALBUM_PER_PAGE && game < (page + 1) * ALBUM_PER_PAGE)
    {
        int k = game - page * ALBUM_PER_PAGE;
        DrawBrackets(GFX_BOTTOM, ALBUM_X + (k % 4) * ALBUM_DX, ALBUM_Y + (k / 4) * ALBUM_DY, STICKER, STICKER, true);
    }
    DrawTabs(SECTION_HOME);

    if (g_gameCount == 0)
        DrawStrips(NULL, NULL, NULL);
    else if (Ui_IsAll(game))
    {
        snprintf(text, sizeof(text), "%d", g_gameCount);
        DrawStrips("All games", text, NULL);
    }
    else if (game < g_gameCount)
    {
        snprintf(text, sizeof(text), "%d/%d", g_games[game].unlocked, g_games[game].total);
        DrawStrips(g_games[game].title, text, NULL);
    }
    else
        DrawStrips(NULL, NULL, NULL);
}

// ---- A game's achievements

static void DrawItem(int i, int y)
{
    char text[96], points[16], parts[24];
    bool unlocked = g_unlocked[i];

    Ss_Sprite(GFX_BOTTOM, unlocked ? &BOX_ON : &BOX_OFF, BOX_X - 2, y - 2);
    Draw_TrophyScaled(GFX_BOTTOM, BOX_X + 4, y + 4, 38, Ui_AchievementIcon(i, unlocked));

    // From the right: points (a coin, grey while locked), progress, Missable.
    int right = BOX_X + BOX_W - 6;
    snprintf(points, sizeof(points), "%u", g_points[i]);
    right -= Draw_TextWidth(points, 1);
    Draw_Text(GFX_BOTTOM, right, y + 3, 1, unlocked ? GOLD : SOFT, points, 0);
    right -= COIN.w + 2;
    Ss_Sprite(GFX_BOTTOM, &COIN, right, y + 3);
    right -= 6;
    bool progress = g_partsTotal[i] > 0 && !unlocked;
    if (progress)
        snprintf(parts, sizeof(parts), "%u/%u", g_partsDone[i], g_partsTotal[i]);
    else
        progress = !unlocked && Ui_Measured(i, false, parts, sizeof(parts));
    if (progress)
    {
        right -= Draw_TextWidth(parts, 1);
        Draw_Text(GFX_BOTTOM, right, y + 3, 1, GOLD, parts, 0);
        right -= 6;
    }
    if (g_missable[i] && !unlocked)
    {
        // (Just "!" when the name would hardly fit: the full view says it in full.)
        const char *tag = right - (BOX_X + 46) - Draw_TextWidth("Missable", 1) < 116 ? "!" : "Missable";
        right -= Draw_TextWidth(tag, 1) + 10;
        DrawTag(GFX_BOTTOM, right, y + 3, tag, MISSABLE);
        right -= 6;
    }

    const int tx = BOX_X + 46;
    Ui_Ellipsize(text, sizeof(text), g_names[i], right - tx);
    Draw_Text(GFX_BOTTOM, tx, y + 2, 1, unlocked ? UNLOCKED : INK, text, 0);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    Ui_DrawWrapped(GFX_BOTTOM, tx, y + 18, BOX_X + BOX_W - 6 - tx, 12, SOFT, description, 2);

    if (i == g_selected)
        DrawBrackets(GFX_BOTTOM, BOX_X, y, BOX_W, BOX_H, false);
}

// A scroll bar at x from y0, h tall: a groove and a red tab, for shown of total, from first on.
static void DrawScrollBar(int x, int y0, int h, int first, int shown, int total)
{
    if (total <= shown)
        return;
    Draw_RoundRect(GFX_BOTTOM, x, y0, 6, h, 3, (Color){ 176, 184, 196 });
    int th = h * shown / total, most = total - shown;
    th = th < 14 ? 14 : th;
    first = first < 0 ? 0 : first > most ? most : first;
    int ty = y0 + (h - th) * first / most;
    Draw_RoundRect(GFX_BOTTOM, x - 1, ty, 8, th, 3, (Color){ 120, 26, 22 });
    Draw_RoundRect(GFX_BOTTOM, x, ty + 1, 6, th - 2, 3, (Color){ 200, 52, 40 });
}

static void DrawList(int game, int scroll, bool loaded)
{
    char text[48];
    Ss_Background(GFX_BOTTOM, &BG_LIST);
    if (g_count == 0)
    {
        if (loaded)
            DrawMessage(124, "No achievements for this game", "");
    }
    else
    {
        Ss_Clip(LIST_CLIP0, LIST_CLIP1);
        int first = scroll / LIST_PITCH;
        for (int i = first; i < g_count; i++)
        {
            int y = LIST_TOP + i * LIST_PITCH - scroll;
            if (y >= LIST_CLIP1)
                break;
            DrawItem(i, y);
        }
        Ss_Clip(0, SCREEN_HEIGHT);
        DrawScrollBar(SCROLL_X, LIST_TOP + 2, LIST_CLIP1 - LIST_TOP - 8, scroll, LIST_ROWS * LIST_PITCH, g_count * LIST_PITCH);
    }
    if (game < g_gameCount)
    {
        const Game *g = &g_games[game];
        snprintf(text, sizeof(text), "%d/%d   %d/%d", g->unlocked, g->total, g->earned, g->points);
        DrawStrips(NULL, text, NULL);
    }
    else
        DrawStrips(NULL, NULL, NULL);
}

// An achievement in full: its picture, Unlocked/Locked, points, Missable, its name, what to do,
// and its parts (two columns when one isn't enough).
static void DrawParts(int i, int x, int y, int width, int bottom)
{
    char text[64];
    int  parts = g_partsTotal[i], first = g_partFirst[i], line = 12;

    snprintf(text, sizeof(text), "Parts: %u of %d done", g_partsDone[i], parts);
    Draw_Rect(GFX_BOTTOM, x, y, width, 1, (Color){ 200, 180, 120 });
    Draw_Text(GFX_BOTTOM, x, y + 3, 1, INK, text, 0);
    int top = y + 18, rows = (bottom - top) / line;
    if (rows < 1)
        return;
    // Theme API 15: the app scrolls them past the room (left to right, then down); in an older app the
    // first ones show, the last place saying how many more there are.
    PartsView v;
    bool more = false;
    if (HasApi(15, THEME_API_SIZE_15))
        theme_api->Ui_PartsView(i, rows, top, line, &v);
    else
    {
        PartsView_Make(parts, rows, 0, &v);
        more = v.lines > v.rows;
    }
    if (!more && v.lines > v.rows)
    {
        snprintf(text, sizeof(text), "%d-%d of %d", v.first + 1, v.first + v.count, parts);
        Draw_Text(GFX_BOTTOM, x + width - Draw_TextWidth(text, 1), y + 3, 1, SOFT, text, 0);
    }
    int columnW = width / v.columns;
    for (int k = 0; k < v.count; k++)
    {
        int  part = first + v.first + k;
        bool last = more && k == v.count - 1, done = !last && g_partDone[part];
        int  cx = x + (k % v.columns) * columnW, cy = top + (k / v.columns) * line;
        if (last)
            snprintf(text, sizeof(text), "and %d more", parts - v.first - k);
        else
            Ui_Ellipsize(text, sizeof(text), g_partNames[part], columnW - 14);
        if (!last)
        {
            Draw_RoundRect(GFX_BOTTOM, cx, cy + 3, 7, 7, 3, done ? (Color){ 60, 160, 70 } : (Color){ 170, 160, 150 });
            if (!done)
                Draw_RoundRect(GFX_BOTTOM, cx + 1, cy + 4, 5, 5, 2, (Color){ 236, 232, 222 });
        }
        Draw_Text(GFX_BOTTOM, cx + 10, cy, 1, done ? UNLOCKED : SOFT, text, 0);
    }
}

static void DrawDetails(void)
{
    char text[32];
    int  i = g_selected;
    bool unlocked = g_unlocked[i];
    const int left = 24, width = 272, bottom = 222;

    Ss_Background(GFX_BOTTOM, unlocked ? &BG_DETAILS_ON : &BG_DETAILS_OFF);
    Draw_TrophyScaled(GFX_BOTTOM, 22, 32, 48, Ui_AchievementIcon(i, unlocked));
    int x = 80;
    x += DrawTag(GFX_BOTTOM, x, 34, unlocked ? "Unlocked" : "Locked", unlocked ? ON : GREY_TAG) + 8;
    Ss_Sprite(GFX_BOTTOM, &COIN, x, 35);
    snprintf(text, sizeof(text), "%u pts", g_points[i]);
    Draw_Text(GFX_BOTTOM, x + COIN.w + 3, 34, 1, unlocked ? GOLD : SOFT, text, 0);
    if (g_missable[i])
        DrawTag(GFX_BOTTOM, 296 - Draw_TextWidth("Missable", 1) - 10, 34, "Missable", unlocked ? GREY_TAG : MISSABLE);
    int y = Ui_DrawWrapped(GFX_BOTTOM, 80, 54, 216, 14, unlocked ? UNLOCKED : INK, g_names[i], 2);
    y = y < 84 ? 84 : y;

    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    char measured[32], line[48];
    bool progress = g_partsTotal[i] == 0 && Ui_Measured(i, true, measured, sizeof(measured));
    y = Ui_DrawWrapped(GFX_BOTTOM, left, y, width, 13, SOFT, description, g_partsTotal[i] > 0 ? 3 : 6);
    if (g_partsTotal[i] > 0)
        DrawParts(i, left, y + 4, width, bottom);
    if (progress)
    {
        snprintf(line, sizeof(line), "Progress: %s", measured);
        Draw_Text(GFX_BOTTOM, left, y + 6, 1, INK, line, 0);
    }

    snprintf(text, sizeof(text), "%d of %d", i + 1, g_count);
    DrawStrips(text, NULL, NULL);
}

// ---- The store: its items as cards of the shop's paper on its wallpaper, a list moved through
// with Up/Down like the achievements

static void DrawStoreItem(int i, int y)
{
    const StoreItem *item = Store_Item(i);
    bool owned = Store_Owned(i);
    const char *needs = owned ? NULL : Store_Needs(i);
    char name[64];

    Ss_Sprite(GFX_BOTTOM, &STORE_ROW, BOX_X - 2, y - 2);
    Draw_Darken(GFX_BOTTOM, BOX_X + 3, y + 5, 38, 38, 6, 60);
    Draw_RoundRect(GFX_BOTTOM, BOX_X + 4, y + 3, 38, 38, 6, WHITE);
    Draw_TrophyScaled(GFX_BOTTOM, BOX_X + 6, y + 5, 34, Ui_StoreIcon(i));
    // The icon is a rounded tile cut from black: a white ring over its edge hides the dark fringe.
    Draw_RoundRing(GFX_BOTTOM, BOX_X + 5, y + 4, 36, 36, 6, 2, WHITE, 16);

    // The price tag at the right: the price, or Owned / Free / Locked.
    int right = BOX_X + BOX_W - 6, w;
    if (needs != NULL)
    {
        w = TagWord("Locked");
        DrawTagWord(right - w / 2, y + 3, "Locked", SOFT);
    }
    else
    {
        if (owned || item->price == 0)
            w = TagWord(owned ? "Owned" : "Free");
        else
        {
            static const Picture *const digits[10] = { &PRICE_0, &PRICE_1, &PRICE_2, &PRICE_3, &PRICE_4,
                                                       &PRICE_5, &PRICE_6, &PRICE_7, &PRICE_8, &PRICE_9 };
            char text[12];
            snprintf(text, sizeof(text), "%d", item->price);
            w = 6 + PLAYCOIN.w + 3 + 5;
            for (const char *c = text; *c; c++)
                w += digits[*c - '0']->w + 1;
        }
        DrawPrice(right - w / 2, y + 3, item->price, owned);
    }
    right -= w + 6;

    // Its name, and what it is (or, while locked, what unlocks it, in red).
    const int tx = BOX_X + 50;
    Ui_Ellipsize(name, sizeof(name), item->name, right - tx);
    Draw_Text(GFX_BOTTOM, tx, y + 3, 1, owned || needs ? SOFT : INK, name, 0);
    Ui_DrawWrapped(GFX_BOTTOM, tx, y + 17, BOX_X + BOX_W - 8 - tx, 12, needs ? MISSABLE : SOFT,
                   needs ? needs : item->description, 2);
    if (i == g_selected)
        DrawBrackets(GFX_BOTTOM, BOX_X, y, BOX_W, BOX_H, false);
}

static void DrawStore(int scroll, bool loaded)
{
    char text[32];
    Ss_Background(GFX_BOTTOM, &BG_STORE);
    snprintf(text, sizeof(text), "%d", g_coins > 0 ? g_coins : 0);

    if (g_count == 0)
    {
        if (loaded)
            DrawMessage(116, "Nothing for sale yet", "Things to spend your Play Coins on will show up here in an update.");
    }
    else
    {
        Ss_Clip(STRIP_H, STORE_CLIP1);
        for (int i = scroll / LIST_PITCH; i < g_count; i++)
        {
            int y = LIST_TOP + i * LIST_PITCH - scroll;
            if (y >= STORE_CLIP1)
                break;
            DrawStoreItem(i, y);
        }
        Ss_Clip(0, SCREEN_HEIGHT);
        // (An app with theme API 14 scrolls the items only as far as STORE_SHOWN; older ones, as the other lists.)
        int shown = HasApi(14, THEME_API_SIZE_14) ? STORE_SHOWN : LIST_ROWS * LIST_PITCH;
        DrawScrollBar(SCROLL_X, LIST_TOP + 2, LIST_ROWS * LIST_PITCH - 14, scroll, shown, g_count * LIST_PITCH);
    }
    DrawTabs(SECTION_STORE);
    DrawStrips(NULL, g_coins >= 0 ? text : NULL, g_coins >= 0 ? &PLAYCOIN : NULL);
}

static void DrawBottom(int game, int scroll, bool details, bool loaded)
{
    if (g_picking)
        DrawAlbum(game);
    else if (Ui_IsStore(game))
        DrawStore(scroll, loaded);
    else if (game >= g_gameCount)
    {
        Ss_Background(GFX_BOTTOM, &BG_LIST);
        DrawStrips(NULL, NULL, NULL);
    }
    else if (details)
        DrawDetails();
    else
        DrawList(game, scroll, loaded);
}

// ---- The settings (X): the title screen's save-file cards, orange for the one picked

typedef struct { Color band, body, field; } CardColors;
static const CardColors ORANGE_CARD = { { 255, 170, 85 }, { 255, 238, 170 }, { 255, 255, 238 } };
static const CardColors BLUE_CARD = { { 102, 204, 238 }, { 221, 255, 238 }, { 255, 255, 255 } };

// Line i of the settings (or of the list of themes or sounds): its name on the card's band with the
// punch hole, its value in the field, what it does under them.
static void DrawCard(int i, int y, bool here)
{
    UiSetting set;
    Ui_Setting(i, &set);
    const CardColors *c = here ? &ORANGE_CARD : &BLUE_CARD;
    const int x = BOX_X, w = BOX_W, band = 17;
    Draw_Darken(GFX_BOTTOM, x - 1, y + 2, w, BOX_H, 4, 60);
    Draw_RoundRect(GFX_BOTTOM, x, y, w, BOX_H, 4, c->band);
    Draw_Rect(GFX_BOTTOM, x, y + band, w, BOX_H - band - 3, c->body);
    // The punch hole: the panel showing through, a brown rim.
    Draw_RoundRect(GFX_BOTTOM, x + 5, y + 4, 9, 9, 4, (Color){ 136, 102, 51 });
    Draw_RoundRect(GFX_BOTTOM, x + 6, y + 5, 7, 7, 3, (Color){ 214, 220, 226 });
    Draw_Text(GFX_BOTTOM, x + 19, y + 2, 1, INK, set.name, 0);
    if (set.value[0] != '\0')
    {
        char value[40];
        const int most = x + w - 5 - (x + 19 + Draw_TextWidth(set.name, 1) + 8);
        Ui_Ellipsize(value, sizeof(value), set.value, most - 12);
        int tw = Draw_TextWidth(value, 1), fw = tw + 12 < 60 ? 60 : tw + 12;
        Draw_RoundRect(GFX_BOTTOM, x + w - 5 - fw, y + 2, fw, 14, 4, c->field);
        Color color = strcmp(set.value, "On") == 0 ? ON : strcmp(set.value, "Off") == 0 ? OFF
                    : g_menu != MENU_SETTINGS ? ON : INK;       // (the theme or sounds in use)
        Draw_Text(GFX_BOTTOM, x + w - 5 - fw + (fw - tw) / 2, y + 2, 1, color, value, 0);
    }
    Ui_DrawWrapped(GFX_BOTTOM, x + 8, y + band + 2, w - 16, 12, INK, set.description, 2);
    if (here)
        DrawBrackets(GFX_BOTTOM, x, y, w, BOX_H, false);
}

static void DrawSettingsBottom(int item)
{
    const int count = Ui_MenuCount();
    // Scrolled in pixels where the app says so (theme API 14: it moves with the stylus), else by lines.
    const int scroll = HasApi(14, THEME_API_SIZE_14) ? *theme_api->g_menuScrollPixels : g_menuScroll * LIST_PITCH;
    Ss_Background(GFX_BOTTOM, &BG_LIST);
    Ss_Clip(LIST_CLIP0, LIST_CLIP1);
    for (int i = scroll / LIST_PITCH; i < count; i++)
    {
        int y = LIST_TOP + i * LIST_PITCH - scroll;
        if (y >= LIST_CLIP1)
            break;
        DrawCard(i, y, i == item);
    }
    Ss_Clip(0, SCREEN_HEIGHT);
    DrawScrollBar(SCROLL_X, LIST_TOP + 2, LIST_CLIP1 - LIST_TOP - 8, scroll, LIST_ROWS * LIST_PITCH, count * LIST_PITCH);
    DrawStrips(Ui_MenuTitle(), NULL, NULL);
}

// ---- The top screens of the Library, the settings and the Store

// A yellow box under the board (row 0 or 1): a name, and what it is at the right.
static void DrawFact(int row, const char *name, const char *value)
{
    int y = RECENT_Y + 21 * row;
    Ss_Sprite(GFX_TOP, &YBOX, RECENT_X, y);
    Draw_Text(GFX_TOP, RECENT_X + 24, y + 3, 1, INK, name, 0);
    Draw_Text(GFX_TOP, RECENT_X + 220 - Draw_TextWidth(value, 1), y + 3, 1, GOLD, value, 0);
}

// The Library's top: the highlighted game like Home's, with when it was last played and for how long.
static void DrawLibraryTop(int game, int heroLevel)
{
    char text[48];
    (void)heroLevel;
    DrawTopBase();
    if (game < 0 || game >= g_gameCount)
    {
        DrawPlate("Library");
        Ui_DrawWrapped(GFX_TOP, BOARD_L, BOARD_ROW1 + 8, BOARD_R - BOARD_L, LINE_H + 3, INK,
                       g_gameCount == 0 ? "No games with achievements found." : g_libraryQuery[0] != '\0' ? "No games match your search. B clears it."
                                                 : "No games to show. SELECT changes what's shown.", 4);
        return;
    }
    DrawGameBoard(&g_games[game]);
    Ui_LastPlayed(game, text, sizeof(text));
    DrawFact(0, "Last played", text);
    PlayTime(game, text, sizeof(text));
    if (text[0] != '\0')
    {
        DrawFact(1, "Play time", text);
        Ss_Sprite(GFX_TOP, &CLOCK, RECENT_X + 6, RECENT_Y + 21 + 3);
    }
}

// A theme's picture (theme API 12) in the frame's window, as much of it as fits from the left (like
// its icon in the store's list): drawn wider, then the wall put back beside the window.
#define PREVIEW_W   (ICON_SHOWN * 5 / 3)
static void PreviewDone(void)
{
    Draw_Pixels(GFX_TOP, ICON_X + ICON_SHOWN, ICON_Y, PREVIEW_W - ICON_SHOWN, ICON_SHOWN,
                BG_TOP.data + ((size_t)(ICON_X + ICON_SHOWN) * BG_TOP.h + (BG_TOP.h - ICON_Y - ICON_SHOWN)) * 3, BG_TOP.h * 3);
}

// The settings' top: the highlighted line on the nameplate, all of what it does on the board; in the
// frame its value, or the theme's picture.
static void DrawSettingsTop(int item)
{
    UiSetting set;
    Ui_Setting(item, &set);
    DrawTopBase();
    if (g_menu == MENU_THEMES && HasApi(12, THEME_API_SIZE_12) &&
        theme_api->Ui_DrawThemePreview(GFX_TOP, item, ICON_X, ICON_Y, PREVIEW_W, ICON_SHOWN))
        PreviewDone();
    else
    {
        const char *value = set.value[0] != '\0' ? set.value : set.name;
        Color color = strcmp(value, "On") == 0 ? ON : strcmp(value, "Off") == 0 ? OFF : INK;
        char shown[32];
        Ui_Ellipsize(shown, sizeof(shown), value, ICON_SHOWN - 4);
        Draw_Text(GFX_TOP, ICON_X + (ICON_SHOWN - Draw_TextWidth(shown, 1)) / 2, ICON_Y + (ICON_SHOWN - LINE_H) / 2, 1, color, shown, 0);
    }
    DrawPlate(set.name);
    Ui_DrawWrapped(GFX_TOP, BOARD_L, BOARD_ROW1 + 2, BOARD_R - BOARD_L, LINE_H + 2, INK, set.description, 5);
}

// The Store's top: the highlighted item on the nameplate, its picture in the frame, its price and
// what it is on the board, the Play Coins and how much is owned under it.
static void DrawStoreTop(int heroLevel)
{
    char text[64];
    (void)heroLevel;
    const StoreItem *item = g_count > 0 ? Store_Item(g_selected) : NULL;
    DrawTopBase();
    if (item == NULL)
    {
        DrawStoreBoard();
        return;
    }
    if (HasApi(12, THEME_API_SIZE_12) && theme_api->Ui_DrawStorePreview(GFX_TOP, g_selected, ICON_X, ICON_Y, PREVIEW_W, ICON_SHOWN))
        PreviewDone();
    else
        Draw_TrophyScaled(GFX_TOP, ICON_X, ICON_Y, ICON_SHOWN, Ui_StoreIcon(g_selected));
    DrawPlate(item->name);

    // The price (or Owned, Free, Locked), then what it is, or what unlocks it.
    bool owned = Store_Owned(g_selected);
    const char *needs = owned ? NULL : Store_Needs(g_selected);
    Ss_Sprite(GFX_TOP, &LBL_PRICE, BOARD_L - 2 - 4, BOARD_ROW1 - 4);
    if (owned || needs != NULL || item->price == 0)
    {
        const char *word = owned ? "Owned" : needs != NULL ? "Locked" : "Free";
        Draw_Text(GFX_TOP, BOARD_R - Draw_TextWidth(word, 1), BOARD_ROW1 + 1, 1, needs != NULL ? SOFT : UNLOCKED, word, 0);
    }
    else
    {
        snprintf(text, sizeof(text), "%d", item->price);
        DrawNumbers(GFX_TOP, BOARD_R + 2, BOARD_ROW1, text);
        int w = 4;
        for (const char *c = text; *c; c++)
            w += Digit(*c)->w - 2;
        Ss_Sprite(GFX_TOP, &PLAYCOIN, BOARD_R + 2 - w - PLAYCOIN.w - 2, BOARD_ROW1 + 1);
    }
    int y = BOARD_ROW1 + 24, lines = 4;
    if (needs != NULL)
    {
        int below = Ui_DrawWrapped(GFX_TOP, BOARD_L, y, BOARD_R - BOARD_L, LINE_H + 2, MISSABLE, needs, 2);
        lines -= (below - y) / (LINE_H + 2);
        y = below;
    }
    Ui_DrawWrapped(GFX_TOP, BOARD_L, y, BOARD_R - BOARD_L, LINE_H + 2, INK, item->description, lines);

    // Under the board: the Play Coins to spend, how many items are owned.
    if (g_coins >= 0)
        snprintf(text, sizeof(text), "%d", g_coins);
    DrawFact(0, "Play Coins", g_coins >= 0 ? text : "?");
    Ss_Sprite(GFX_TOP, &PLAYCOIN, RECENT_X + 6, RECENT_Y + 3);
    snprintf(text, sizeof(text), "%d of %d", Store_OwnedCount(), Store_Count());
    DrawFact(1, "Owned", text);
}

// ---- The Library's bottom screen

// The Library's bottom: the search field and the sort's tab over a page of smaller stickers, a bar
// under each for how far it's done.
static void DrawLibraryTools(void)
{
    static const char *const SHORT[SORT_COUNT] = { "Recent", "Name", "Most done", "Least done", "Points" };
    char text[64], label[64];
    const int right = LIB_FIELD_X + LIB_FIELD_W - 7;
    if (g_libraryQuery[0] != '\0')
    {
        // What was searched for, how many games it found, and an x (B clears it).
        Draw_RoundRect(GFX_BOTTOM, right - 12, LIB_FIELD_Y + 4, 12, 12, 6, SOFT);
        for (int k = 0; k < 5; k++)
        {
            Draw_Rect(GFX_BOTTOM, right - 9 + k, LIB_FIELD_Y + 7 + k, 1, 1, WHITE);
            Draw_Rect(GFX_BOTTOM, right - 5 - k, LIB_FIELD_Y + 7 + k, 1, 1, WHITE);
        }
        snprintf(text, sizeof(text), "%d of %d", g_libraryCount, g_gameCount);
        int countX = right - 16 - Draw_TextWidth(text, 1);
        Draw_Text(GFX_BOTTOM, countX, LIB_FIELD_Y + 3, 1, SOFT, text, 0);
        Ui_Ellipsize(label, sizeof(label), g_libraryQuery, countX - 6 - (LIB_FIELD_X + 22));
        Draw_Text(GFX_BOTTOM, LIB_FIELD_X + 22, LIB_FIELD_Y + 3, 1, INK, label, 0);
    }
    else
    {
        if (g_libraryShow != SHOW_ALL)
            snprintf(text, sizeof(text), "Search %d: %s", g_libraryCount, Ui_ShowName(g_libraryShow));
        else
            snprintf(text, sizeof(text), "Search %d game%s", g_gameCount, g_gameCount == 1 ? "" : "s");
        Draw_Text(GFX_BOTTOM, LIB_FIELD_X + 22, LIB_FIELD_Y + 3, 1, SOFT, text, 0);
        Ss_Sprite(GFX_BOTTOM, &BTN_Y, right - BTN_Y.w, LIB_FIELD_Y + 4);
    }
    // The sort on its sticky tab, at the right (the filter is in the field, or the count).
    snprintf(text, sizeof(text), "%s", SHORT[g_librarySort]);
    const int sortX = LIB_FIELD_X + LIB_FIELD_W + 8, most = LIB_PANEL_X + LIB_PANEL_W - sortX;
    Ui_Ellipsize(label, sizeof(label), text, most - 28);
    int w = Draw_TextWidth(label, 1) + 28;
    Ss_Stretch(GFX_BOTTOM, &SORT_TAB, LIB_PANEL_X + LIB_PANEL_W - w - 4, LIB_FIELD_Y - 4, w + 8, 14);
    Draw_Text(GFX_BOTTOM, LIB_PANEL_X + LIB_PANEL_W - w + 20, LIB_FIELD_Y + 3, 1, INK, label, 0);
}

// Where the k-th sticker shown on the Library's page goes.
static void LibraryCell(int k, int *x, int *y)
{
    *x = LIB_GRID_X + (k % LIB_COLS) * LIB_CELL;
    *y = LIB_GRID_Y + (k / LIB_COLS) * LIB_CELL;
}

static void DrawLibraryGame(int i, int k)
{
    const Game *g = &g_games[g_library[i]];
    int x, y;
    LibraryCell(k, &x, &y);
    DrawSticker(g, x, y, LIB_STICKER);
    Draw_RoundRect(GFX_BOTTOM, x, y + LIB_STICKER + 3, LIB_STICKER, 5, 2, BAR_TRACK_C);
    if (g->total > 0 && g->unlocked > 0)
    {
        int fill = LIB_STICKER * (g->unlocked > g->total ? g->total : g->unlocked) / g->total;
        Draw_RoundRect(GFX_BOTTOM, x, y + LIB_STICKER + 3, fill < 5 ? 5 : fill, 5, 2, BAR_FILL_C);
    }
}

// The sort and filter sheet: two columns of the title screen's file cards, Sort by and Show; the
// chosen one of each with its hole filled in, the highlighted one orange in the red brackets.
static void DrawSortSheet(void)
{
    char text[80];
    Ss_Background(GFX_BOTTOM, &BG_SETTINGS);
    for (int column = 0; column < 2; column++)
    {
        int x = SORT_COL_X(column), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
        Draw_Text(GFX_BOTTOM, x + 2, SORT_TOP - 16, 1, SOFT, column == 0 ? "Sort by" : "Show", 0);
        for (int k = 0; k < lines; k++)
        {
            int  y = SORT_TOP + k * SORT_PITCH, line = column == 0 ? k : SORT_COUNT + k;
            bool chosen = column == 0 ? k == g_librarySort : k == g_libraryShow, here = line == g_sortCursor;
            const CardColors *c = here ? &ORANGE_CARD : &BLUE_CARD;
            Draw_Darken(GFX_BOTTOM, x - 1, y + 2, SORT_W, SORT_H, 3, 60);
            Draw_RoundRect(GFX_BOTTOM, x, y, SORT_W, SORT_H, 3, c->band);
            Draw_Rect(GFX_BOTTOM, x, y + 3, SORT_W, SORT_H - 6, c->body);
            Draw_RoundRect(GFX_BOTTOM, x + 5, y + 6, 9, 9, 4, (Color){ 136, 102, 51 });
            Draw_RoundRect(GFX_BOTTOM, x + 6, y + 7, 7, 7, 3, chosen ? MISSABLE : WHITE);
            Draw_Text(GFX_BOTTOM, x + 19, y + 4, 1, INK, column == 0 ? Ui_SortName(k) : Ui_ShowName(k), 0);
            if (here)
                DrawBrackets(GFX_BOTTOM, x, y, SORT_W, SORT_H, false);
        }
    }
    snprintf(text, sizeof(text), "%d of %d games shown: %s, %s.", g_libraryCount, g_gameCount,
             Ui_ShowName(g_libraryShow), Ui_SortName(g_librarySort));
    Ui_DrawWrapped(GFX_BOTTOM, 26, 185, BOTTOM_WIDTH - 52, 12, INK, text, 2);
    DrawStrips("Sort and filter", NULL, NULL);
}

static void DrawLibraryBottom(void)
{
    char text[16];
    if (g_sortOpen)
    {
        DrawSortSheet();
        return;
    }
    Ss_Background(GFX_BOTTOM, &BG_LIBRARY);
    DrawLibraryTools();
    if (g_libraryCount == 0)
    {
        DrawMessage(LIB_PANEL_Y + LIB_PANEL_H / 2 - 6, g_gameCount == 0 ? "No games yet" : "No games match",
                    g_gameCount == 0 ? "" : g_libraryQuery[0] != '\0' ? "B clears the search." : "SELECT changes what's shown.");
    }
    int shown = LIB_COLS * LIB_ROWS, first = g_libraryTop * LIB_COLS;
    for (int k = 0; k < shown && first + k < g_libraryCount; k++)
        DrawLibraryGame(first + k, k);
    if (g_librarySelected >= first && g_librarySelected < first + shown && g_librarySelected < g_libraryCount)
    {
        int x, y;
        LibraryCell(g_librarySelected - first, &x, &y);
        DrawBrackets(GFX_BOTTOM, x - 1, y - 1, LIB_STICKER + 2, LIB_STICKER + 2, false);
    }
    DrawScrollBar(LIB_PANEL_X + LIB_PANEL_W - 9, LIB_PANEL_Y + 6, LIB_PANEL_H - 12, g_libraryTop, LIB_ROWS,
                    (g_libraryCount + LIB_COLS - 1) / LIB_COLS);
    DrawTabs(SECTION_LIBRARY);
    if (g_libraryCount > 0)
    {
        const Game *g = &g_games[g_library[g_librarySelected]];
        snprintf(text, sizeof(text), "%d/%d", g->unlocked, g->total);
        DrawStrips(g->title, text, NULL);
    }
    else
        DrawStrips(NULL, NULL, NULL);
}

// What's at x, y on the Library's bottom screen (ThemeSections.libraryAt).
static int LibraryAt(int x, int y)
{
    if (g_sortOpen)
    {
        for (int column = 0; column < 2; column++)
            for (int k = 0; k < (column == 0 ? SORT_COUNT : SHOW_COUNT); k++)
            {
                int left = SORT_COL_X(column), top = SORT_TOP + k * SORT_PITCH;
                if (x >= left && x < left + SORT_W && y >= top && y < top + SORT_H)
                    return column == 0 ? k : SORT_COUNT + k;
            }
        return LIBRARY_TAP_NONE;
    }
    if (y >= LIB_FIELD_Y - 2 && y < LIB_FIELD_Y + LIB_FIELD_H + 2)
        return x < LIB_FIELD_X + LIB_FIELD_W + 4 ? LIBRARY_TAP_SEARCH : LIBRARY_TAP_SORT;
    for (int k = 0; k < LIB_COLS * LIB_ROWS; k++)
    {
        int cx, cy, i = g_libraryTop * LIB_COLS + k;
        LibraryCell(k, &cx, &cy);
        if (i < g_libraryCount && x >= cx - 6 && x < cx + LIB_STICKER + 6 && y >= cy - 4 && y < cy + LIB_STICKER + 10)
            return i;
    }
    return LIBRARY_TAP_NONE;
}

static const ThemeSections SECTIONS_STICKERSTAR =
{
    .libraryColumns = LIB_COLS,
    .libraryRows = LIB_ROWS,
    .drawLibraryTop = DrawLibraryTop,
    .drawStoreTop = DrawStoreTop,
    .drawLibraryBottom = DrawLibraryBottom,
    .libraryAt = LibraryAt,
};

// ---- Popups: the game's own window for its system messages, over the dimmed top screen

static void DrawDialogButton(int cx, int y, int w, const char *button, const char *label)
{
    const Picture *b = ButtonPicture(button);
    int x = cx - w / 2, bw = b ? b->w + 5 : 0, gx = cx - (bw + Draw_TextWidth(label, 1)) / 2;
    Ss_Stretch(GFX_TOP, &POPUP_BTN, x, y, w, 10);
    if (b)
        Ss_Sprite(GFX_TOP, b, gx, y + 6);
    Draw_Text(GFX_TOP, gx + bw, y + 5, 1, POPUP_INK, label, 0);
}

// A popup's text as rows that fit: a line that's too long goes on in the next row.
#define POPUP_ROWS  9
typedef struct { char text[72]; Color color; } PopupRow;

static int PopupRows(PopupRow *rows, int count, const char *line, Color color, int width)
{
    while (*line != '\0' && count < POPUP_ROWS)
    {
        PopupRow *r = &rows[count++];
        int all = strlen(line), n = Draw_TextWidth(line, 1) <= width ? all : Draw_TextFit(line, 1, width);
        if (n < all)
            for (int k = n; k > 0; k--)
                if (line[k] == ' ')
                {
                    n = k;
                    break;
                }
        n = n < 1 ? 1 : n > (int)sizeof(r->text) - 1 ? (int)sizeof(r->text) - 1 : n;
        memcpy(r->text, line, n);
        r->text[n] = '\0', r->color = color;
        for (line += n; *line == ' ';)
            line++;
    }
    return count;
}

static void DrawPopup(bool alone)
{
    PopupText t;
    PopupRow  rows[POPUP_ROWS];
    char      text[64];

    Ui_PopupText(&t);
    if (alone)
    {
        Ss_Background(GFX_TOP, &BG_TOP);
        Ss_Background(GFX_BOTTOM, &BG_PAGE);
    }
    Draw_Depth(0);
    Draw_Darken(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, 0, 110);

    // The text stays inside the window's double border.
    const int w = POPUP.w - 10, x = (TOP_WIDTH - w) / 2, room = w - 42;
    int  count = 0;
    if (t.showCode)
    {
        snprintf(text, sizeof(text), "Error 0x%08lX", t.code);
        count = PopupRows(rows, count, text, POPUP_SOFT, room);
    }
    for (int i = 0; i < t.lineCount; i++)
        count = PopupRows(rows, count, t.lines[i], i == 0 || (t.centred && !t.emphasizeFirst) ? POPUP_INK : POPUP_SOFT, room);

    bool buttons = t.buttonA != NULL || t.buttonB != NULL;
    const int pitch = count > 6 ? 13 : 15;      // (a long one closes up a little)
    int  h = 44 + pitch * count + (t.progress ? 20 : 0) + (buttons ? 36 : 0) + 18;
    h = h > POPUP.h - 10 ? POPUP.h - 10 : h;
    int  y = (SCREEN_HEIGHT - h) / 2;
    DrawWindow(GFX_TOP, x, y, w, h);
    Ui_Ellipsize(text, sizeof(text), t.title, room);
    CentredText(GFX_TOP, y + 17, t.problem ? MISSABLE : POPUP_INK, text);
    Draw_Rect(GFX_TOP, x + 21, y + 34, room, 1, (Color){ 150, 170, 225 });

    int ly = y + 41;
    for (int i = 0; i < count; i++, ly += pitch)
        if (t.centred)
            CentredText(GFX_TOP, ly, rows[i].color, rows[i].text);
        else
            Draw_Text(GFX_TOP, x + 21, ly, 1, rows[i].color, rows[i].text, 0);
    if (t.progress)
    {
        const int bx = x + 21;
        Draw_RoundRect(GFX_TOP, bx, ly + 5, room, 10, 4, (Color){ 56, 84, 190 });
        Draw_RoundRect(GFX_TOP, bx + 1, ly + 6, room - 2, 8, 3, WHITE);
        int fill = t.total > 0 && t.done > 0 ? (int)((s64)(room - 4) * (t.done > t.total ? t.total : t.done) / t.total) : 0;
        if (fill > 0)
            Draw_RoundRect(GFX_TOP, bx + 2, ly + 7, fill < 6 ? 6 : fill, 6, 2, (Color){ 96, 130, 224 });
    }

    // One or both of B and A, as wide as the longer label needs.
    const int by = y + h - 44;
    int bw = 116;
    for (int k = 0; k < 2; k++)
    {
        const char *label = k ? t.buttonA : t.buttonB;
        int need = label != NULL ? Draw_TextWidth(label, 1) + 42 : 0;
        bw = need > bw ? need : bw;
    }
    bw = bw > POPUP_BTN.w ? POPUP_BTN.w : bw;
    bool both = t.buttonA != NULL && t.buttonB != NULL;
    if (t.buttonB != NULL)
        DrawDialogButton(TOP_WIDTH / 2 - (both ? bw / 2 + 8 : 0), by, bw, "B", t.buttonB);
    if (t.buttonA != NULL)
        DrawDialogButton(TOP_WIDTH / 2 + (both ? bw / 2 + 8 : 0), by, bw, "A", t.buttonA);
}

// ---- The share screen: the picture hung in a big museum frame; the QR code on a white card

#define QR_QUIET    4
#define QR_MOST     160

// size x size RGB pixels from from x from ones, smoothly (each from the four nearest).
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

    Draw_Depth(0);
    Ss_Background(GFX_TOP, &BG_SHARE_TOP);
    ScaleImage(v.preview, SHARE_PREVIEW, shown, SHARE_SHOWN);
    Draw_Image(GFX_TOP, SHARE_X, SHARE_Y, SHARE_SHOWN, SHARE_SHOWN, shown);
}

static void DrawShareBottom(void)
{
    ShareView v;
    Share_View(&v);
    Color tone = v.tone == SHARE_GOOD ? ON : v.tone == SHARE_BAD ? OFF : SOFT;

    Ss_Background(GFX_BOTTOM, &BG_PAGE);
    switch (v.state)
    {
        case SHARE_OPENING:
            DrawMessage(120, "Making the image...", "");
            return;
        case SHARE_SERVING:
        {
            int total = v.qrSize + 2 * QR_QUIET;
            int module = QR_MOST / total > 4 ? 4 : QR_MOST / total;
            int box = total * module, x = (BOTTOM_WIDTH - box) / 2, y = 24 + (166 - box) / 2;
            Draw_Darken(GFX_BOTTOM, x - 7, y - 1, box + 10, box + 10, 9, 70);
            Draw_RoundRect(GFX_BOTTOM, x - 5, y - 5, box + 10, box + 10, 9, WHITE);
            for (int my = 0; my < v.qrSize; my++)
                for (int mx = 0; mx < v.qrSize; mx++)
                    if (Share_QrModule(mx, my))
                        Draw_Rect(GFX_BOTTOM, x + (QR_QUIET + mx) * module, y + (QR_QUIET + my) * module, module, module, QR_DARK);
            Ss_Sprite(GFX_BOTTOM, &NOTE, 20 - 4, 196 - 4);
            CentredText(GFX_BOTTOM, 199, INK, "Scan with a phone on the same Wi-Fi");
            CentredText(GFX_BOTTOM, 215, v.status[0] != '\0' ? tone : SOFT, v.status[0] != '\0' ? v.status : v.url);
            break;
        }
        case SHARE_MAKING:
            DrawMessage(110, "Getting the image ready...", "");
            if (v.status[0] != '\0')
            {
                Ss_Sprite(GFX_BOTTOM, &NOTE, 20 - 4, 196 - 4);
                CentredText(GFX_BOTTOM, 207, tone, v.status);
            }
            break;
        case SHARE_NO_MEMORY:
            DrawMessage(110, "Couldn't make the image", "There wasn't enough memory for it.");
            break;
        default:
        {
            bool failed = v.state == SHARE_SERVER_FAILED;
            DrawMessage(108, failed ? "Couldn't start sharing" : "No Wi-Fi connection", failed ?
                        "See /achievements/share.log for why." :
                        "Connect the 3DS to Wi-Fi to send the image to your phone. It's sent from the 3DS "
                        "itself, so the phone must be on the same network.");
            Ss_Sprite(GFX_BOTTOM, &NOTE, 20 - 4, 196 - 4);
            CentredText(GFX_BOTTOM, v.status[0] != '\0' ? 199 : 207, INK, "Press A to save it to the SD card instead.");
            if (v.status[0] != '\0')
                CentredText(GFX_BOTTOM, 215, tone, v.status);
            break;
        }
    }
    DrawStrips("Share", NULL, NULL);
}

// ---- In games: the tracker's banner and its list (theme.h ThemeOverlay), laid out like the bottom
// screen here. The list's screens are flat colours instead of the textures: the tracker's file has a
// size limit (192 KB), and flat pictures pack small. The banner is only 30 rows, so it keeps its paper.

static const Color OV_BLUE = { 44, 86, 180 }, OV_COVER = { 120, 26, 22 }, OV_PAGE = { 236, 230, 212 };
static const Color OV_PANEL_EDGE = { 140, 148, 160 }, OV_PANEL = { 214, 220, 226 }, OV_PANEL_IN = { 226, 232, 236 };
static const Color OV_CARD_EDGE = { 200, 184, 140 }, OV_CARD = { 250, 246, 232 }, OV_PICKED_EDGE = { 240, 150, 60 };

static OvColor Ov(Color c)
{
    return (OvColor){ c.r, c.g, c.b, 0 };
}

static void OvSetText(OvText *t, const char *format, int show, int x, int y, Color color)
{
    snprintf(t->format, sizeof(t->format), "%s", format);
    t->show = (u8)show, t->align = OV_CENTRE, t->font = OV_FONT_SMALL;
    t->x = (s16)x, t->y = (s16)y;
    t->color = t->complete = Ov(color);
}

static void OverlayLayoutSs(OverlayLayout *l)
{
    l->lineH[OV_FONT_SMALL] = LINE_H;
    l->lineH[OV_FONT_LARGE] = 2 * LINE_H;

    OvList *li = &l->list;
    li->top = LIST_TOP, li->pitch = LIST_PITCH, li->height = BOX_H, li->view = LIST_ROWS * LIST_PITCH;
    li->clipTop = LIST_CLIP0, li->clipBottom = LIST_CLIP1;
    li->iconX = BOX_X + 4, li->iconY = 4, li->iconSize = 38;
    li->nameX = BOX_X + 46, li->nameY = 2, li->nameGap = 6;
    li->badgeRight = BOX_X + BOX_W - 6, li->badgeY = 3, li->badgeGap = 4;
    li->descX = BOX_X + 46, li->descY = 18, li->descWidth = BOX_W - 52, li->descLineH = 12, li->descLines = 2;
    li->emptyX = BOTTOM_WIDTH / 2, li->emptyY = 120, li->emptyAlign = OV_CENTRE;
    li->nameOn = Ov(UNLOCKED), li->nameOff = Ov(INK), li->descOn = li->descOff = Ov(SOFT), li->empty = Ov(SOFT);
    snprintf(li->pointsFormat, sizeof(li->pointsFormat), "%%1 pts");
    OvSetText(&li->texts[0], "%1/%2", OV_SHOW_UNLOCKED, BOTTOM_WIDTH / 2, 2, STRIP_GOLD);
    li->scroll = (OvScroll){ .x = SCROLL_X, .y = LIST_TOP + 2, .w = 6, .h = LIST_CLIP1 - LIST_TOP - 8, .radius = 3, .minThumb = 14,
                             .track = Ov((Color){ 176, 184, 196 }), .thumb = Ov((Color){ 200, 52, 40 }) };

    OvDetails *d = &l->details;
    d->iconX = 22, d->iconY = 32;
    d->statusX = 80, d->statusY = 34, d->missableRight = 296, d->missableY = 34, d->badgeGap = 6;
    d->pointsX = 80, d->pointsY = 54;
    d->nameX = 24, d->nameY = 84, d->nameWidth = 272, d->nameLineH = 14, d->nameLines = 2;
    d->descGap = 4, d->descLineH = 13, d->partLines = 3, d->partsGap = 6, d->bottom = 222;
    d->nameOn = Ov(UNLOCKED), d->nameOff = Ov(INK), d->desc = Ov(SOFT), d->pointsOn = Ov(GOLD), d->pointsOff = Ov(SOFT);
    d->partsHeading = Ov(INK), d->partDone = Ov(UNLOCKED), d->partOpen = Ov(SOFT), d->measured = Ov(INK);
    snprintf(d->pointsFormat, sizeof(d->pointsFormat), "%%1 points");
    OvSetText(&d->texts[0], "%1 of %2", OV_SHOW_POSITION, BOTTOM_WIDTH / 2, 2, WHITE);

    l->blocked = (OvBlocked){ .iconY = 40, .titleY = 102, .textY = 124, .width = 252, .lineH = 15, .gap = 6,
                              .title = Ov(INK), .text = Ov(SOFT) };
    l->banner = (OvBanner){ .titleX = 30, .titleY = 1, .textX = 30, .textY = 14, .right = BOTTOM_WIDTH - 12, .gap = 6,
                            .title = Ov((Color){ 110, 70, 30 }), .text = Ov(INK), .rightText = Ov(GOLD) };
    for (int s = 0; s < OV_BADGES; s++)
    {
        OvBadge *b = &l->badges[s];
        b->padLeft = b->padRight = 5, b->textDy = 1, b->text = Ov(WHITE);
    }
}

static Color BadgeFill(int style)
{
    switch (style)
    {
        case OV_BADGE_POINTS:
        case OV_BADGE_PROGRESS:         return GOLD;
        case OV_BADGE_UNLOCKED:         return ON;
        case OV_BADGE_MISSABLE:         return MISSABLE;
        default:                        return GREY_TAG;
    }
}

// The album page in flat colours, the list's panel on it (or a card for an achievement in full),
// the prompts, and a strip in the middle for the tracker's text (if it has any there).
static void OvScreen(bool list, bool strip)
{
    Draw_Rect(GFX_BOTTOM, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, OV_BLUE);
    Draw_RoundRect(GFX_BOTTOM, 3, 6, 314, 230, 6, OV_COVER);
    Draw_RoundRect(GFX_BOTTOM, 3, 8, 307, 224, 5, OV_PAGE);
    if (list)
    {
        Draw_RoundRect(GFX_BOTTOM, 8, 14, 296, 212, 9, OV_PANEL_EDGE);
        Draw_RoundRect(GFX_BOTTOM, 11, 17, 290, 206, 7, OV_PANEL);
        Draw_RoundRect(GFX_BOTTOM, 14, 20, 284, 200, 5, OV_PANEL_IN);
    }
    else
    {
        Draw_RoundRect(GFX_BOTTOM, 14, 24, 290, 202, 6, OV_CARD_EDGE);
        Draw_RoundRect(GFX_BOTTOM, 16, 26, 286, 198, 5, OV_CARD);
    }
    int left = 6;
    if (g_tabs[TAB_LEFT].key != 0)
        left += Hint(&g_tabs[TAB_LEFT], left, true) + 4;
    const int w = 96;
    if (strip)
        Ss_Stretch(GFX_BOTTOM, &STRIP, (BOTTOM_WIDTH - w) / 2 < left ? left : (BOTTOM_WIDTH - w) / 2, 0, w, 8);
}

static void OverlayDraw(int piece, int arg, int x, int y, int w, int under)
{
    (void)under;
    switch (piece)
    {
        case OVERLAY_PIECE_LIST:
            OvScreen(true, true);
            break;
        case OVERLAY_PIECE_DETAILS:
        case OVERLAY_PIECE_BLOCKED:
            OvScreen(false, piece == OVERLAY_PIECE_DETAILS);
            break;
        case OVERLAY_PIECE_ROW:     // a paper card (the picked one with an orange edge and the brackets)
            Draw_Darken(GFX_BOTTOM, BOX_X - 1, y + 2, BOX_W, BOX_H, 6, 60);
            Draw_RoundRect(GFX_BOTTOM, BOX_X, y, BOX_W, BOX_H, 6, arg ? OV_PICKED_EDGE : OV_CARD_EDGE);
            Draw_RoundRect(GFX_BOTTOM, BOX_X + 2, y + 2, BOX_W - 4, BOX_H - 4, 5, OV_CARD);
            if (arg)
                DrawBrackets(GFX_BOTTOM, BOX_X, y, BOX_W, BOX_H, false);
            break;
        case OVERLAY_PIECE_BADGE:
            Draw_RoundRect(GFX_BOTTOM, x, y, w, 15, 3, BadgeFill(arg));
            break;
        case OVERLAY_PIECE_BANNER:  // a torn strip of warm crumpled paper with the star (the game's scrap paper)
            Ss_Sprite(GFX_BOTTOM, &BANNER, 0, 0);
            break;
    }
}

static const ThemeOverlay OVERLAY_STICKERSTAR = { OverlayLayoutSs, OverlayDraw };

// ---- The rest

static void DrawLoading(void)
{
    Ss_Background(GFX_TOP, &BG_TOP);
    Ss_Background(GFX_BOTTOM, &BG_PAGE);
    DrawPlate("Loading...");
}

// The hints along the top and the tabs along the bottom take taps, and the Store's items scroll
// clear of the raised tab (theme API 14; older apps: the hints and tabs only show).
static const ThemeTaps TAPS_STICKERSTAR =
{
    .tabAt = HintAt,
    .sectionAt = SectionAt,
    .storeListHeight = STORE_SHOWN,
};

static void Reset(void)
{
    Theme_SetFlags(&THEME_STICKERSTAR, THEME_FLAG_NO_BACKGROUND);
    Theme_PickTaps(&THEME_STICKERSTAR, PickAt);
    Theme_SetOverlay(&THEME_STICKERSTAR, &OVERLAY_STICKERSTAR);
    Theme_SetSections(&THEME_STICKERSTAR, &SECTIONS_STICKERSTAR);
    if (HasApi(14, THEME_API_SIZE_14))
        theme_api->Theme_SetTaps(&THEME_STICKERSTAR, &TAPS_STICKERSTAR);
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

const Theme THEME_STICKERSTAR =
{
    .id = "stickerstar",
    .name = "Sticker Star",
    .description = "Paper Mario: Sticker Star's museum and sticker album.",
    .font = DRAW_FONT_SYSTEM,
    .listTop = LIST_TOP,
    .listHeight = LIST_ROWS * LIST_PITCH,
    .boxHeight = LIST_PITCH,
    .tabWidth = 90,
    .tabTop = SCREEN_HEIGHT,        // (the hints are along the top: apps with theme API 14 ask HintAt; older ones take
                                    // taps on hints only from a row down, so none)
    .minPositions = 1,
    .gameList = true,
    .pickColumns = 4,
    .fadeTop = PAGE_RGB,
    .fadeBottom = PAGE_RGB,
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

THEME_MODULE_DEFINE(THEME_STICKERSTAR, "stickerstar", "Sticker Star", "Paper Mario: Sticker Star's museum and sticker album.")
