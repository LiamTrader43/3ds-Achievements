// The "GameCube" theme: in the spirit of the GameCube's menu, drawn from scratch (nothing of
// Nintendo's, no logo): deep indigo, glass panels and small glass cubes, the A prompt on a green
// button and B on a red one. Choosing a game: the games (and the store) as blocks on a memory card
// below, the highlighted one's details on top; a game open: the same top, its achievements as
// glass rows below.
//
// The glass, glows and cubes are drawn into the theme's own images (smooth edges, see-through
// colours), which the app then copies to the screen whole: the top screen's page once (Draw_Hero),
// the bottom screen each time it changes (Draw_FadeToGradient with nothing to fade). Text, icons
// and bars go on top through the app's own drawing.
//
// In the store (achievements/store/items.txt). To change it, give your copy an id of its own: the app
// puts a bought theme's own file back (docs/creating-themes.md).
#include "theme.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "hero.h"
#include "share.h"
#include "share_image.h"
#include "ui.h"
#include "update.h"

// Sold from the store, also to released apps with theme API 2: kept at that version so they
// keep loading it (theme_module.h). Missable marks (API 3), parts (API 4), each achievement's own
// picture (API 5) and measured progress (API 6) are read through the ThemeApi only when the app
// has them, and taps on the memory card's blocks (API 7) work only in an app that has them.
#define THEME_MODULE_API    2
#include "theme_module.h"           // after every other header

#ifdef THEME_MODULE
static bool HasApi(u32 version, u32 size)
{
    return theme_api->version >= version && theme_api->size >= size;
}
static bool HasMissable(void)   { return HasApi(3, THEME_API_SIZE_3); }
static bool HasParts(void)      { return HasApi(4, THEME_API_SIZE_4); }
static bool HasIcons(void)      { return HasApi(5, THEME_API_SIZE_5); }
static bool HasMeasured(void)   { return HasApi(6, THEME_API_SIZE_6); }
static bool HasPickTaps(void)   { return HasApi(7, THEME_API_SIZE_7); }
static bool HasIdleImages(void) { return HasApi(7, THEME_API_SIZE_7); }
static bool HasOverlay(void)    { return HasApi(8, THEME_API_SIZE_8); }
static bool HasSections(void)   { return HasApi(11, THEME_API_SIZE_11); }
static bool HasPreviews(void)   { return HasApi(12, THEME_API_SIZE_12); }    // pictures of the themes
static bool HasPlayTime(void)   { return HasApi(13, THEME_API_SIZE_13); }    // play time from the 3DS's play log
static bool HasScrollPixels(void) { return HasApi(14, THEME_API_SIZE_14); }  // the settings' scroll in pixels
static bool HasPartsView(void)  { return HasApi(15, THEME_API_SIZE_15); }    // parts scroll in the full view
#define API_FIELD(name)     (*theme_api->name)
#else                               // built into the app (e.g. a PC harness)
static bool HasMissable(void)   { return true; }
static bool HasParts(void)      { return true; }
static bool HasIcons(void)      { return true; }
static bool HasMeasured(void)   { return true; }
static bool HasPickTaps(void)   { return true; }
static bool HasIdleImages(void) { return true; }
static bool HasOverlay(void)    { return true; }
static bool HasSections(void)   { return true; }
static bool HasPreviews(void)   { return true; }
static bool HasPlayTime(void)   { return true; }
static bool HasScrollPixels(void) { return true; }
static bool HasPartsView(void)  { return true; }
#define API_FIELD(name)     (name)
#endif
#ifdef GC_NO_SECTIONS               // (a PC test: the theme as an app without sections sees it)
#undef HasSections
#define HasSections()       false
#endif

static const u16 *Icon(int i, bool unlocked)
{
    return HasIcons() ? API_FIELD(Ui_AchievementIcon)(i, unlocked) : Ui_Trophy(unlocked);
}
static bool Missable(int i)     { return HasMissable() && API_FIELD(g_missable)[i]; }
static int  PartsDone(int i)    { return HasParts() ? API_FIELD(g_partsDone)[i] : 0; }
static int  PartsTotal(int i)   { return HasParts() ? API_FIELD(g_partsTotal)[i] : 0; }
static bool Measured(int i, bool full, char *out, size_t size)
{
    return HasMeasured() && API_FIELD(Ui_Measured)(i, full, out, size);
}

extern const Theme THEME_GAMECUBE;

// Tells the app (theme API 7) that the top screen never shows the game's background, so it doesn't
// fade it (and redraw the top screen for that) when another game is chosen.
static void TellApp(void)
{
    if (HasIdleImages())
        API_FIELD(Theme_SetFlags)(&THEME_GAMECUBE, THEME_FLAG_NO_BACKGROUND);
}

// Home, Library and Store (theme API 11): an app that has them shows the 7 games played most
// recently on the memory card, every game in the Library, the store in a tab of its own. An older
// app keeps the card of every game with the store at its end.
static bool Sections(void)      { return HasSections() && API_FIELD(Ui_Sections)(); }
static int  Section(void)       { return Sections() ? API_FIELD(g_section) : SECTION_HOME; }
static bool IsAll(int i)        { return Sections() && API_FIELD(Ui_IsAll)(i); }
static int  HomeGames(void)     { return Sections() ? API_FIELD(Ui_HomeGames)() : g_gameCount; }

// ---- Colours
static const Color BG_TOP = { 30, 22, 70 };             // the background: deep indigo into near black
static const Color BG_BOTTOM = { 8, 6, 22 };
static const Color INDIGO = { 106, 90, 230 };           // glass
static const Color LAVENDER = { 200, 188, 255 };        // edges, the selection, bars
static const Color WHITE = { 255, 255, 255 };
static const Color SOFT = { 160, 150, 215 };            // labels, descriptions
static const Color DIM = { 110, 102, 160 };             // locked, empty
static const Color GOLD = { 255, 200, 70 };             // points
static const Color TRACK = { 24, 19, 52 };              // an empty bar
static const Color GREEN_BUTTON = { 20, 180, 120 };     // the A button
static const Color RED_BUTTON = { 225, 70, 70 };        // the B button
static const Color GREY_BUTTON = { 120, 118, 150 };     // the others
static const Color CUBE_TOP = { 165, 150, 255 };
static const Color CUBE_LEFT = { 104, 88, 222 };
static const Color CUBE_RIGHT = { 66, 52, 160 };
static const Color ON = { 90, 230, 140 };
static const Color OFF = { 120, 112, 160 };
static const Color GOOD = { 110, 225, 150 };
static const Color BAD = { 240, 96, 90 };
static const Color MISSABLE = { 245, 130, 80 };
static const Color COIN_RIM = { 170, 116, 24 };
static const Color COIN_FACE = { 255, 204, 80 };
static const Color DIALOG_TOP = { 44, 36, 104 };
static const Color DIALOG_BOTTOM = { 22, 18, 56 };
static const Color QR_DARK = { 20, 16, 40 };
#define BG_TOP_RGB      { 30, 22, 70 }
#define BG_BOTTOM_RGB   { 8, 6, 22 }

// ---- Layout
#define DEPTH_PAGE      -3              // 3D: the page (background, glass, text) a little behind,
#define DEPTH_ICON      3               // the chosen game's icon in front,
#define DEPTH_POPUP     8               // popups in front of everything
#define LIST_TOP        24              // the bottom screen's rows
#define LIST_ROWS       3
#define ROW_X           20
#define ROW_W           (308 - ROW_X)
#define ROW_H           56
#define ROW_PITCH       62
#define ROW_TEXT_X      (ROW_X + 58)
#define CLIP_TOP        (LIST_TOP - 2)
#define CLIP_BOTTOM     (LIST_TOP + LIST_ROWS * ROW_PITCH)
#define TAB_Y           216
#define TAB_H           18
#define TAB_TAP_W       104
#define TAB_TAP_TOP     210
#define CARD_BLOCKS     8               // blocks on a page of the card: 4 across, 2 down
#define CARD_TOP        6               // the card's top edge (the game count just inside it)
#define CARD_BOTTOM     (TAB_Y - 6)     // and its bottom edge, just above the button prompts
#define CARD_NAME_Y     (CARD_BOTTOM - 19)      // the chosen one's name, along the card's bottom
#define CARD_COLUMNS    4
#define BLOCK           60
#define COIN_SIZE       11

// ---- Drawing into the theme's own images (framebuffer order: column by column, each bottom row
// first, BGR), with smooth edges and see-through colours.

#define COLUMN          (SCREEN_HEIGHT * 3)

typedef struct
{
    u8  *p;
    int  off;           // columns before x = 0 (the top's margins)
    int  width;         // columns in all
    int  y0, y1;        // only these rows are drawn
} Canvas;

static u8 s_top[HERO_BYTES] __attribute__((aligned(4)));           // the top screen's page
static u8 s_bottom[BOTTOM_WIDTH * COLUMN] __attribute__((aligned(4)));
static bool s_topReady;

static float Abs(float v)       { return v < 0 ? -v : v; }
static float Max(float a, float b) { return a > b ? a : b; }
static float Min(float a, float b) { return a < b ? a : b; }
static float Clamp01(float v)   { return v < 0 ? 0 : v > 1 ? 1 : v; }

// The C library's maths isn't there for add-ons.
static float Sqrt(float x)
{
    if (x <= 0)
        return 0;
    union { float f; u32 i; } u = { x };
    u.i = 0x1FBD1DF5 + (u.i >> 1);
    float y = u.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}

static inline u8 *At(const Canvas *c, int x, int y)
{
    return c->p + (x + c->off) * COLUMN + (SCREEN_HEIGHT - 1 - y) * 3;
}

static inline bool Inside(const Canvas *c, int x, int y)
{
    return x + c->off >= 0 && x + c->off < c->width && y >= c->y0 && y < c->y1;
}

// color over pixel p, a of 256.
static inline void Mix(u8 *p, Color color, int a)
{
    if (a <= 0)
        return;
    if (a >= 256)
    {
        p[0] = color.b, p[1] = color.g, p[2] = color.r;
        return;
    }
    p[0] = (u8)(p[0] + (((int)color.b - p[0]) * a >> 8));
    p[1] = (u8)(p[1] + (((int)color.g - p[1]) * a >> 8));
    p[2] = (u8)(p[2] + (((int)color.r - p[2]) * a >> 8));
}

static Color Lerp(Color a, Color b, int t, int of)
{
    Color c = { (u8)(a.r + (b.r - a.r) * t / of), (u8)(a.g + (b.g - a.g) * t / of), (u8)(a.b + (b.b - a.b) * t / of) };
    return c;
}

static Color Background(int y)
{
    return Lerp(BG_TOP, BG_BOTTOM, y, SCREEN_HEIGHT - 1);
}

static Color Mixed(Color under, Color over, int a)
{
    Color c = { (u8)(under.r + ((over.r - under.r) * a >> 8)), (u8)(under.g + ((over.g - under.g) * a >> 8)),
                (u8)(under.b + ((over.b - under.b) * a >> 8)) };
    return c;
}

// The background: one column built, copied across.
static void CanvasBackground(Canvas *c)
{
    u8 *first = c->p;
    for (int y = 0; y < SCREEN_HEIGHT; y++)
    {
        Color col = Background(y);
        u8 *p = first + (SCREEN_HEIGHT - 1 - y) * 3;
        p[0] = col.b, p[1] = col.g, p[2] = col.r;
    }
    for (int x = 1; x < c->width; x++)
        memcpy(c->p + x * COLUMN, first, COLUMN);
}

// How far pixel centre (px, py) is outside a rounded box (negative inside).
static float BoxDistance(float px, float py, float x0, float y0, float x1, float y1, float r)
{
    float hx = (x1 - x0) * 0.5f - r, hy = (y1 - y0) * 0.5f - r;
    float qx = Abs(px - (x0 + x1) * 0.5f) - hx, qy = Abs(py - (y0 + y1) * 0.5f) - hy;
    float ox = Max(qx, 0), oy = Max(qy, 0);
    float outside = ox == 0 ? oy : oy == 0 ? ox : Sqrt(ox * ox + oy * oy);      // (no root along a side)
    return outside + Min(Max(qx, qy), 0) - r;
}

// Glass is lit from above: a sheen fading down its top part (GLASS_SHEEN of 256 at the very top,
// gone GLASS_SHEEN_END of the way down) and an edge brighter along the top than the bottom.
#define GLASS_SHEEN         96
#define GLASS_SHEEN_END     0.55f

// A glass panel: tint over what's there (a of 256) and a lighter edge (edge of 256), the same width
// all round. lit: the sheen, and the edge brighter at the top and dimmer at the bottom (left out on
// small or empty pieces). uniform: what's under its middle columns is the same in each (the plain
// background, or one panel inside another), so one is worked out and copied to the others.
static void Glass(Canvas *c, int x0, int y0, int x1, int y1, int r, Color tint, int a, int edge, bool lit, bool uniform)
{
    const Color shine = { 255, 255, 255 };
    const float height = (float)(y1 - y0);
    int middle = x0 + r + 1;
    for (int x = x0; x < x1; x++)
    {
        if (uniform && x > middle && x < x1 - r - 1)
        {
            int ya = y0 > c->y0 ? y0 : c->y0, yb = y1 < c->y1 ? y1 : c->y1;
            if (yb > ya && x + c->off >= 0 && x + c->off < c->width && middle + c->off >= 0)
                memcpy(At(c, x, yb - 1), At(c, middle, yb - 1), (size_t)(yb - ya) * 3);
            continue;
        }
        for (int y = y0; y < y1; y++)
        {
            if (!Inside(c, x, y))
                continue;
            float d = BoxDistance(x + 0.5f, y + 0.5f, x0, y0, x1, y1, r);
            float cover = Clamp01(0.5f - d);
            if (cover <= 0)
                continue;
            float rim = cover - Clamp01(0.5f - (d + 1.0f));
            u8 *p = At(c, x, y);
            Mix(p, tint, (int)(a * cover));
            if (lit)
            {
                float down = (y + 0.5f - y0) / height;      // 0 at the top, 1 at the bottom
                float sheen = 1 - down / GLASS_SHEEN_END;
                if (sheen > 0)
                    Mix(p, shine, (int)(GLASS_SHEEN * sheen * sheen * cover));
                int e = (int)(edge * rim * (1.3f - 0.75f * down));
                Mix(p, LAVENDER, e > 256 ? 256 : e);
            }
            else
                Mix(p, LAVENDER, (int)(edge * rim));
        }
    }
}

// The selection: a lavender edge with a soft glow around a rounded box.
static void Selection(Canvas *c, int x0, int y0, int x1, int y1, int r)
{
    const int spread = 6;
    for (int x = x0 - spread; x < x1 + spread; x++)
        for (int y = y0 - spread; y < y1 + spread; y++)
        {
            if (!Inside(c, x, y))
                continue;
            // Only near the edge: skip what's well inside quickly.
            if (x > x0 + r + 3 && x < x1 - r - 3 && y > y0 + 3 && y < y1 - 3)
            {
                y = y1 - 4;
                continue;
            }
            if (x > x0 + 3 && x < x1 - 3 && y > y0 + r + 3 && y < y1 - r - 3)
            {
                y = y1 - r - 4;
                continue;
            }
            float d = BoxDistance(x + 0.5f, y + 0.5f, x0 - 1, y0 - 1, x1 + 1, y1 + 1, r + 1);
            u8 *p = At(c, x, y);
            if (d > 0 && d < spread)
            {
                float k = 1 - d / spread;
                Mix(p, LAVENDER, (int)(150 * k * k));
            }
            float ring = Clamp01(0.5f - d) - Clamp01(0.5f - (d + 2.0f));
            Mix(p, LAVENDER, (int)(256 * ring));
        }
}

// A soft round glow.
static void Glow(Canvas *c, float cx, float cy, float r, Color color, int peak)
{
    for (int x = (int)(cx - r); x <= (int)(cx + r); x++)
        for (int y = (int)(cy - r); y <= (int)(cy + r); y++)
        {
            if (!Inside(c, x, y))
                continue;
            float dx = (x + 0.5f - cx) / r, dy = (y + 0.5f - cy) / r, d = dx * dx + dy * dy;
            if (d >= 1)
                continue;
            float k = 1 - Sqrt(d);
            Mix(At(c, x, y), color, (int)(peak * k * k));
        }
}

// A filled four-sided shape (convex), its edges smoothed (16 samples a pixel).
static void Quad(Canvas *c, const float *xs, const float *ys, Color color, int a)
{
    float minX = xs[0], maxX = xs[0], minY = ys[0], maxY = ys[0];
    for (int i = 1; i < 4; i++)
    {
        minX = Min(minX, xs[i]), maxX = Max(maxX, xs[i]);
        minY = Min(minY, ys[i]), maxY = Max(maxY, ys[i]);
    }
    float area = 0;
    for (int i = 0; i < 4; i++)
        area += xs[i] * ys[(i + 1) & 3] - xs[(i + 1) & 3] * ys[i];
    float sign = area < 0 ? -1.0f : 1.0f;
    for (int x = (int)minX - 1; x <= (int)maxX + 1; x++)
        for (int y = (int)minY - 1; y <= (int)maxY + 1; y++)
        {
            if (!Inside(c, x, y))
                continue;
            int hits = 0;
            for (int s = 0; s < 16; s++)
            {
                float px = x + ((s & 3) + 0.5f) / 4, py = y + ((s >> 2) + 0.5f) / 4;
                bool in = true;
                for (int i = 0; i < 4 && in; i++)
                {
                    int j = (i + 1) & 3;
                    in = sign * ((xs[j] - xs[i]) * (py - ys[i]) - (ys[j] - ys[i]) * (px - xs[i])) >= 0;
                }
                hits += in;
            }
            if (hits > 0)
                Mix(At(c, x, y), color, a * hits / 16);
        }
}

static Color Scaled(Color c, int k)         // k of 256 (more than 256 lightens, up to white)
{
    int r = c.r * k >> 8, g = c.g * k >> 8, b = c.b * k >> 8;
    Color out = { (u8)(r > 255 ? 255 : r), (u8)(g > 255 ? 255 : g), (u8)(b > 255 ? 255 : b) };
    return out;
}

// A glass cube seen from above at an angle, centred on (cx, cy), its edges size pixels long, each
// face cut into grid x grid tiles.
static void Cube(Canvas *c, float cx, float cy, float size, int grid, int a)
{
    const float h = 0.8660254f * size, half = 0.5f * size;
    // Each face: a corner and its two sides.
    const float faces[3][6] = {
        { cx - h, cy - half, h, -half, h, half },          // top
        { cx - h, cy - half, h, half, 0, size },           // left
        { cx, cy, h, -half, 0, size },                     // right
    };
    const Color colors[3] = { CUBE_TOP, CUBE_LEFT, CUBE_RIGHT };
    float gap = grid > 1 ? (size / 40 > 0.5f ? size / 40 : 0.5f) / size : 0;
    for (int f = 0; f < 3; f++)
    {
        const float *q = faces[f];
        float xs[4] = { q[0], q[0] + q[2], q[0] + q[2] + q[4], q[0] + q[4] };
        float ys[4] = { q[1], q[1] + q[3], q[1] + q[3] + q[5], q[1] + q[5] };
        Quad(c, xs, ys, grid > 1 ? Scaled(colors[f], 190) : colors[f], a);     // the seams
        if (grid <= 1)
            continue;
        for (int i = 0; i < grid; i++)
            for (int j = 0; j < grid; j++)
            {
                float a0 = (float)i / grid + gap / 2, a1 = (float)(i + 1) / grid - gap / 2;
                float b0 = (float)j / grid + gap / 2, b1 = (float)(j + 1) / grid - gap / 2;
                float tx[4] = { q[0] + q[2] * a0 + q[4] * b0, q[0] + q[2] * a1 + q[4] * b0,
                                q[0] + q[2] * a1 + q[4] * b1, q[0] + q[2] * a0 + q[4] * b1 };
                float ty[4] = { q[1] + q[3] * a0 + q[5] * b0, q[1] + q[3] * a1 + q[5] * b0,
                                q[1] + q[3] * a1 + q[5] * b1, q[1] + q[3] * a0 + q[5] * b1 };
                int lift = f == 0 ? 256 + 30 * (grid - 1 - i) / grid : 256 + 46 * (grid - 1 - j) / grid;
                Quad(c, tx, ty, Scaled(colors[f], lift), a);
            }
    }
}

// A prompt's button: round for a letter, a pill for a longer name (SELECT): its width.
static int ButtonWidth(const char *button)
{
    return button[0] != '\0' && button[1] != '\0' ? Draw_TextWidth(button, 1) + 8 : 12;
}

// A prompt's pill and its button (the text goes on after): its width.
static int PromptPill(Canvas *c, int x, int y, const char *button, const char *label, bool right, bool pressed)
{
    int bw = ButtonWidth(button), w = 14 + bw + Draw_TextWidth(label, 1), x0 = right ? x - w : x;
    Glass(c, x0, y, x0 + w, y + TAB_H, 9, pressed ? LAVENDER : INDIGO, pressed ? 110 : 60, 70, false, false);
    Color b = strcmp(button, "A") == 0 ? GREEN_BUTTON : strcmp(button, "B") == 0 ? RED_BUTTON : GREY_BUTTON;
    Glass(c, x0 + 3, y + 3, x0 + 3 + bw, y + 15, 6, b, 256, 120, false, false);
    return w;
}

// The prompt's text on its pill.
static void PromptText(gfxScreen_t screen, int x, int y, const char *button, const char *label, bool right)
{
    int bw = ButtonWidth(button), w = 14 + bw + Draw_TextWidth(label, 1), x0 = right ? x - w : x;
    Draw_Text(screen, x0 + 3 + bw / 2 - Draw_TextWidth(button, 1) / 2, y + 3, 1, WHITE, button, 0);
    Draw_Text(screen, x0 + 7 + bw, y + 3, 1, WHITE, label, 0);
}

// The bottom screen's image onto the screen (into whatever the app is drawing it into).
static void ShowBottom(void)
{
    Draw_FadeToGradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM, 256, s_bottom);
}

// The memory card as last composed in s_bottom: what its blocks looked like, so that choosing
// another game on the same page only redraws the two blocks that changed (DrawCard). Composing
// anything else in s_bottom forgets it.
typedef struct
{
    int page, positions, games, selected, tabLeft, tabRight, tabPressed;
    const char *labelLeft, *labelRight;     // (Home's "A Library" on All: the same button, a wider pill)
} CardLook;
static CardLook s_card;
static bool     s_cardValid;
static u8       s_cardColumn[COLUMN];   // a column of the card's glass, as it is under the blocks
static bool     s_libValid;             // (the same for the Library's grid: LibraryLook)

static Canvas BottomCanvas(void)
{
    Canvas c = { s_bottom, 0, BOTTOM_WIDTH, 0, SCREEN_HEIGHT };
    CanvasBackground(&c);
    s_cardValid = false;
    s_libValid = false;
    return c;
}

// ---- Pieces drawn with the app's own drawing

// Glass straight onto a screen whose background is the plain one (the settings' and share
// screens'): the same colours, worked out from the background under it.
static void ScreenGlass(gfxScreen_t screen, int x, int y, int w, int h, int r, int a)
{
    // The sheen over its top part, then the rest plain; the edge, then its top again (lit from above).
    const int sheen = (int)(h * GLASS_SHEEN_END);
    Draw_RoundRectGradient(screen, x, y, w, h, r, Mixed(Background(y), INDIGO, a), Mixed(Background(y + h - 1), INDIGO, a));
    Draw_RoundRectGradient(screen, x, y, w, sheen, r, Mixed(Mixed(Background(y), INDIGO, a), WHITE, GLASS_SHEEN),
                           Mixed(Background(y + sheen - 1), INDIGO, a));
    Draw_RoundRing(screen, x, y, w, h, r, 1, LAVENDER, 6);
    Draw_ClipRows(y, y + r);
    Draw_RoundRing(screen, x, y, w, h, r, 1, LAVENDER, 4);
    Draw_ClipRows(0, SCREEN_HEIGHT);
}

static void TextRight(gfxScreen_t screen, int right, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, right - Draw_TextWidth(text, scale), y, scale, color, text, 0);
}

static void TextCentred(gfxScreen_t screen, int x, int w, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, x + (w - Draw_TextWidth(text, scale)) / 2, y, scale, color, text, 0);
}

// Text word-wrapped to width, each line centred in it. Returns the y below it.
static int CentredWrapped(gfxScreen_t screen, int x, int y, int width, int lineHeight, Color color, const char *text)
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
        TextCentred(screen, x, width, y, 1, color, line);
        y += lineHeight;
        text += take;
    }
    return y;
}

static void Bar(gfxScreen_t screen, int x, int y, int w, int h, int done, int total, Color color)
{
    Draw_RoundRect(screen, x, y, w, h, h / 2, TRACK);
    if (total > 0 && done > 0)
    {
        int fill = w * (done > total ? total : done) / total;
        fill = fill < h ? h : fill;
        Draw_RoundRect(screen, x, y, fill, h, h / 2, color);
        if (fill > 4 && h > 3)
            Draw_Rect(screen, x + 2, y + 1, fill - 4, 1, Mixed(color, WHITE, 110));
    }
}

// A small label in a rounded outline (points, Missable); its width.
static int Badge(gfxScreen_t screen, int x, int y, const char *text, Color color)
{
    int w = Draw_TextWidth(text, 1) + 12;
    Draw_RoundRect(screen, x, y, w, 15, 7, Mixed(TRACK, color, 50));
    Draw_RoundRing(screen, x, y, w, 15, 7, 1, color, 12);
    Draw_Text(screen, x + 6, y + 1, 1, color, text, 0);
    return w;
}

static int BadgeWidth(const char *text)
{
    return Draw_TextWidth(text, 1) + 12;
}

static void DrawCoin(gfxScreen_t screen, int x, int y)
{
    Draw_RoundRect(screen, x, y, COIN_SIZE, COIN_SIZE, COIN_SIZE / 2, COIN_RIM);
    Draw_RoundRect(screen, x + 2, y + 2, COIN_SIZE - 4, COIN_SIZE - 4, (COIN_SIZE - 4) / 2, COIN_FACE);
}

// "N Play Coins" after a coin; its width. draw: false measures.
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
        DrawCoin(screen, x, y + 1);
        Draw_Text(screen, x + COIN_SIZE + 4, y, 1, color, text, 0);
    }
    return COIN_SIZE + 4 + Draw_TextWidth(text, 1);
}

// The game (or the store's tile) at position i of the card, or NULL (an empty block, Home's "All").
static const Game *PositionGame(int i)
{
    if (Sections())
        return i >= 0 && i < HomeGames() ? &g_games[i] : Ui_IsStore(i) ? &g_storeTile : NULL;
    return i < g_gameCount ? &g_games[i] : Ui_IsStore(i) ? &g_storeTile : NULL;
}

static void DrawGameIcon(gfxScreen_t screen, const Game *g, int x, int y, int size, int dim)
{
    int radius = size / 7;
    if (g->hasIcon)
        Draw_IconScaled(screen, x, y, size, radius, g->icon, dim, NULL, 0);
    else
    {
        Draw_RoundRect(screen, x, y, size, size, radius, TRACK);
        TextCentred(screen, x, size, y + size / 2 - 7, 1, SOFT, "?");
    }
}

// ---- The clock and battery

static struct tm s_now;
static time_t    s_clockMinute;
static int       s_battery = -1;
static bool      s_charging;

static const char *const DAYS[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *const MONTHS[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

static void ReadClock(void)
{
    time_t now = time(NULL);
    s_now = *gmtime(&now);          // the 3DS's clock is already local time
    s_clockMinute = now / 60;
}

// Home Library Store between the tracker and the date, centred in the room left there: grey L and R
// keys (the buttons that switch them) at the ends, the one shown white with a lavender line.
#define SECTION_KEY     14
static void DrawSections(int left, int right)
{
    int gap = 12, kgap = 7, textW = 0;
    for (int i = 0; i < SECTION_COUNT; i++)
        textW += Draw_TextWidth(API_FIELD(Ui_SectionName)(i), 1);
    int w = 2 * (SECTION_KEY + kgap) + textW + (SECTION_COUNT - 1) * gap;
    if (w > right - left - 8)               // (a long date: closer together)
    {
        gap = 8, kgap = 5;
        w = 2 * (SECTION_KEY + kgap) + textW + (SECTION_COUNT - 1) * gap;
    }
    int x = (left + right - w) / 2;
    for (int k = 0; k < 2; k++)
    {
        int kx = k == 0 ? x : x + w - SECTION_KEY;
        const char *letter = k == 0 ? "L" : "R";
        Draw_RoundRect(GFX_TOP, kx, 3, SECTION_KEY, 14, 5, GREY_BUTTON);
        Draw_Text(GFX_TOP, kx + (SECTION_KEY - Draw_TextWidth(letter, 1) + 1) / 2, 3, 1, WHITE, letter, 0);
    }
    int tx = x + SECTION_KEY + kgap, shown = API_FIELD(g_section);
    for (int i = 0; i < SECTION_COUNT; i++)
    {
        const char *name = API_FIELD(Ui_SectionName)(i);
        int tw = Draw_TextWidth(name, 1);
        Draw_Text(GFX_TOP, tx, 3, 1, i == shown ? WHITE : DIM, name, 0);
        if (i == shown)
            Draw_RoundRect(GFX_TOP, tx, 17, tw, 2, 1, LAVENDER);
        tx += tw + gap;
    }
}

// Along the top: the tracker on the left, the date, time and battery on the right (and the
// sections between them; the date without its weekday then, to make room).
static void DrawStatus(void)
{
    char text[40];
    const char *tracker = g_trackerRunning ? "Tracker on" : "Tracker off";
    Draw_RoundRect(GFX_TOP, 6, 6, 7, 7, 3, g_trackerRunning ? ON : OFF);
    Draw_Text(GFX_TOP, 17, 3, 1, SOFT, tracker, 0);

    s_battery = Ui_Battery(&s_charging);
    const int bx = TOP_WIDTH - 28, by = 5;
    Draw_RoundRing(GFX_TOP, bx, by, 20, 9, 2, 1, SOFT, 16);
    Draw_Rect(GFX_TOP, bx + 20, by + 3, 2, 3, SOFT);
    if (s_battery > 0)
        Draw_RoundRect(GFX_TOP, bx + 2, by + 2, 16 * s_battery / 5, 5, 1, s_charging || s_battery > 1 ? ON : BAD);
    int hour = s_now.tm_hour % 12 == 0 ? 12 : s_now.tm_hour % 12;
    if (Sections())
        snprintf(text, sizeof(text), "%s %d   %d:%02d %s", MONTHS[s_now.tm_mon % 12], s_now.tm_mday,
                 hour, s_now.tm_min, s_now.tm_hour < 12 ? "AM" : "PM");
    else
        snprintf(text, sizeof(text), "%s %s %d   %d:%02d %s", DAYS[s_now.tm_wday % 7], MONTHS[s_now.tm_mon % 12], s_now.tm_mday,
                 hour, s_now.tm_min, s_now.tm_hour < 12 ? "AM" : "PM");
    TextRight(GFX_TOP, bx - 8, 3, 1, SOFT, text);
    if (Sections())
        DrawSections(17 + Draw_TextWidth(tracker, 1), bx - 8 - Draw_TextWidth(text, 1));
}

static void DrawVersion(void)
{
    char text[24];
    snprintf(text, sizeof(text), "Ver. %s", Update_AppVersion());
    TextRight(GFX_TOP, TOP_WIDTH - 8, TAB_Y + 3, 1, DIM, text);
}

// ---- The top screen: the chosen game's icon on a plate, its name, its achievements and points, its
// latest unlocks (the store: its Play Coins; an empty block: all games' totals).

#define PLATE_X         20
#define MIDDLE_Y        (SCREEN_HEIGHT / 2 + 12)        // the plate and the panels are centred on this row (low enough to leave the title room)
#define PLATE_Y         (MIDDLE_Y - PLATE_SIZE / 2)
#define PLATE_SIZE      116
#define PLATE_ICON      96
#define INFO_X          150
#define INFO_RIGHT      388
#define STATS_H         58
#define RECENT_H        58
#define STATS_Y         (MIDDLE_Y - (STATS_H + 6 + RECENT_H) / 2)
#define RECENT_Y        (STATS_Y + STATS_H + 6)
// The game's name, centred on the screen, and down it halfway between the status line's letters
// (they end 10 rows below its top, row 3) and the panels: its capitals take rows 2-19 of its line.
#define TITLE_Y         ((3 + 10 + STATS_Y) / 2 - 11)
#define TITLE_W         (TOP_WIDTH - 16)

// ---- The plate with the chosen game's icon on it is a face of a cube, like the GameCube menu's:
// choosing another game turns the cube a quarter, bringing the plate with the new game's icon round
// on the next face (from the right for a later game, from below for the next row of the card, the
// other way for earlier ones). The plate isn't part of the page: it's drawn as the cube (MakeTurn),
// still or turning, from its look kept in s_plateTex.
//
// The cube only turns about a line across the screen, so every screen column (turning sideways) or
// row (turning up or down) of a face shows one line of its picture at one depth: each needs one
// division, and its pixels just step through the picture. Everything is kept in the framebuffer's
// own order (columns, each from the bottom row up, BGR), so the page, the cube and the screen are
// copied a column at a time.

#define PLATE_RADIUS    14
#define ICON_INSET      ((PLATE_SIZE - PLATE_ICON) / 2)
#define ICON_RADIUS     ((float)PLATE_ICON / 7)         // DrawGameIcon's corners
#define FACE_BYTES      (PLATE_SIZE * PLATE_SIZE * 4)
#define TURN_MS         280             // a quarter turn
#define TURN_EYE        3.0f            // how far away the eye is, in plate sizes (the perspective)
#define TURN_SHRINK     0.2f            // the cube draws back this much halfway through
#define TURN_MARGIN     17              // how far past the plate the turning cube can reach
#define TURN_BOX        (PLATE_SIZE + 2 * TURN_MARGIN)
#define TURN_X          (PLATE_X - TURN_MARGIN)
#define TURN_Y          (PLATE_Y - TURN_MARGIN)
#define TURN_COLUMN     (TURN_BOX * 3)  // bytes in a column of s_turnImage
// The little cube at the plate's corner, which stays put while the plate turns: its centre and
// size, and the box its picture is kept in.
#define CORNER_X        (PLATE_X + PLATE_SIZE - 8)
#define CORNER_Y        (PLATE_Y + PLATE_SIZE + 2)
#define CORNER_SIZE     11
#define CORNER_LEFT     (CORNER_X - 12)
#define CORNER_TOP      (CORNER_Y - 13)
#define CORNER_W        24
#define CORNER_H        27
// While turning, an app with theme API 7 redraws only the plate's area (drawIdle): the page is put
// back there up to this column (the game's name starts at INFO_X).
#define AREA_RIGHT      (INFO_X - 1)

// Face texel (x, y): columns of the picture, BGR and how much of the pixel the face covers, the
// colours already times that cover.
#define FACE_AT(face, x, y)     ((face) + ((x) * PLATE_SIZE + (y)) * 4)
// s_turnImage pixel (x, y) of the area: the framebuffer's order (each column from its bottom row up, BGR).
#define TURN_AT(x, y)           (s_turnImage + (x) * TURN_COLUMN + (TURN_BOX - 1 - (y)) * 3)

static u8   s_plateTex[FACE_BYTES] __attribute__((aligned(4)));     // the plate (glass over the page), as a face
static u8   s_iconCover[PLATE_ICON * PLATE_ICON];       // how much of each pixel the icon's rounded square covers
static u8   s_faceTex[2][FACE_BYTES] __attribute__((aligned(4)));   // the cube's faces: the plate with an icon on it
static u32  s_column[PLATE_SIZE + 2];   // a column of a face between two of its columns, see-through above and below
static u8   s_icon[ICON_SIZE * ICON_SIZE * 3];          // an icon being put on a face, RGB rows
static u8   s_corner[CORNER_W * CORNER_H * 4];          // the little cube: RGB and how much it covers
static int  s_faceNew;                  // the s_faceTex coming round (or still); the other goes away
static int  s_shown = -1;               // the position the plate shows (-1: none yet)
static int  s_turnTo = -1;              // the cube: turning to (or showing) this position,
static int  s_turnMs = TURN_MS;         // this far along (TURN_MS: done, still),
static int  s_turnSign;                 // +1 to a later position, -1 to an earlier one,
static bool s_turnRow;                  // a row of the card up or down (else sideways)
static u8   s_turnImage[TURN_BOX * TURN_COLUMN];        // the cube over the page there
static s16  s_turnSpan[TURN_BOX][2];    // each column's cube pixels, rows from..to (none: from >= to)
static int  s_turnDrawnMs = -1;         // the point of the turn s_turnImage shows (-1: none)
static bool s_plateShown;               // the top screen shows the plate (not the settings or share screen)
static int  s_idleLeft;                 // drawIdle frames left to show the turn in (both buffers)
static int  s_turnHold;                 // frames a new turn waits at its start (the whole screen is redrawn)
static bool s_faceToBuild;              // the face coming round isn't built yet (it isn't seen at the start)
// A row turn's rows: whether each is on the face, the picture's two rows it falls between (byte
// offsets in a column) and their weights, and where its pixels start across the picture and how
// far apart they are (16.16 texels).
static bool s_rowOn[TURN_BOX];
static int  s_rowV0[TURN_BOX], s_rowV1[TURN_BOX], s_rowWv0[TURN_BOX], s_rowWv1[TURN_BOX];
static int  s_rowAcross[TURN_BOX], s_rowStep[TURN_BOX];

_Static_assert(PLATE_SIZE * PLATE_SIZE * 3 <= sizeof(s_turnImage) &&
               2 * CORNER_W * COLUMN <= sizeof(s_turnImage), "MakeTop works in s_turnImage");

// sin and cos for -pi/2..pi/2 (no maths library for add-ons).
static float Sin(float x)
{
    float x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}
static float Cos(float x)
{
    return Sin(1.5707963f - Abs(x));
}

// floor(x * 65536) for -256 < x < 32000 (16.16 fixed point).
static inline int Fixed(float x)
{
    return (int)((x + 256.0f) * 65536.0f) - (256 << 16);
}

// What the plate shows is named by a key: a position of the card (as main.c's), or, with the
// sections, a game of the Library, an item of the Store, or nothing (no game found).
#define KEY_LIBRARY     0x10000         // + the game's index in g_games
#define KEY_STORE       0x20000         // + the item's
#define KEY_EMPTY       0x30000
enum { KIND_POSITION, KIND_LIBRARY, KIND_STORE, KIND_EMPTY };

static int KeyKind(int key)
{
    return key >= KEY_EMPTY ? KIND_EMPTY : key >= KEY_STORE ? KIND_STORE : key >= KEY_LIBRARY ? KIND_LIBRARY : KIND_POSITION;
}

// The key for position selected (main.c's) in the section shown.
static int PlateKey(int selected)
{
    if (!Sections())
        return selected;
    switch (Section())
    {
        case SECTION_LIBRARY:
            return selected >= 0 && selected < g_gameCount ? KEY_LIBRARY + selected : KEY_EMPTY;
        case SECTION_STORE:         // the item highlighted, once the list is there; the store before
            return Ui_IsStore(selected) && !g_picking && g_count > 0 && g_selected < Store_Count() ? KEY_STORE + g_selected
                                                                                                 : selected;
        default:
            return selected;
    }
}

// Where key comes in its own list (which way the cube turns to it): the card's position, the
// game's place in the Library's order, the item's.
static int KeyOrder(int key)
{
    if (KeyKind(key) == KIND_LIBRARY)
    {
        for (int k = 0; k < API_FIELD(g_libraryCount); k++)
            if (API_FIELD(g_library)[k] == key - KEY_LIBRARY)
                return k;
        return -1;
    }
    return KeyKind(key) == KIND_STORE ? key - KEY_STORE : key;
}

// What the plate shows for key: nothing, an icon (a game's, the store's, an item's), or every game.
enum { LOOK_NONE, LOOK_ICON, LOOK_ALL };
typedef struct
{
    int        kind;
    const u16 *icon;
    bool       hasIcon;
} PlateLook;

static PlateLook LookOf(int key)
{
    PlateLook look = { LOOK_NONE, NULL, false };
    const Game *g = NULL;
    switch (KeyKind(key))
    {
        case KIND_POSITION:
            if (IsAll(key))
            {
                look.kind = LOOK_ALL;
                return look;
            }
            g = PositionGame(key);
            break;
        case KIND_LIBRARY:
            g = key - KEY_LIBRARY < g_gameCount ? &g_games[key - KEY_LIBRARY] : NULL;
            break;
        case KIND_STORE:
            if (key - KEY_STORE < Store_Count())
            {
                look.kind = LOOK_ICON;
                look.icon = Ui_StoreIcon(key - KEY_STORE);
                look.hasIcon = look.icon != NULL;
            }
            return look;
    }
    if (g != NULL)
        look.kind = LOOK_ICON, look.icon = g->icon, look.hasIcon = g->hasIcon;
    return look;
}

// Home's "All" on the plate: nine small squares, "All N" written under them once it's still.
#define ALL_CELL        18
#define ALL_GAP         7
#define ALL_TOP         14              // the squares' top on the plate
#define ALL_TEXT_Y      (ALL_TOP + 3 * ALL_CELL + 2 * ALL_GAP + 6)

static void AllFace(u8 *face)
{
    const int left = (PLATE_SIZE - (3 * ALL_CELL + 2 * ALL_GAP)) / 2;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
        {
            int x0 = left + c * (ALL_CELL + ALL_GAP), y0 = ALL_TOP + r * (ALL_CELL + ALL_GAP);
            for (int x = x0; x < x0 + ALL_CELL; x++)
                for (int y = y0; y < y0 + ALL_CELL; y++)
                {
                    float cover = Clamp01(0.5f - BoxDistance(x + 0.5f, y + 0.5f, x0, y0, x0 + ALL_CELL, y0 + ALL_CELL, 4));
                    u8 *t = FACE_AT(face, x, y);
                    Color color = y < y0 + ALL_CELL / 2 ? CUBE_TOP : LAVENDER;
                    int a = (int)(200 * cover);
                    t[0] = (u8)(t[0] + ((color.b - t[0]) * a >> 8));        // (inside the plate: the colours aren't scaled)
                    t[1] = (u8)(t[1] + ((color.g - t[1]) * a >> 8));
                    t[2] = (u8)(t[2] + ((color.r - t[2]) * a >> 8));
                }
        }
}

// s_faceTex[index]: the plate with key's icon on it (none for an empty block), the icon enlarged
// 2x smoothly like DrawGameIcon's.
static void BuildFace(int index, int key)
{
    u8 *face = s_faceTex[index];
    memcpy(face, s_plateTex, FACE_BYTES);
    PlateLook look = LookOf(key);
    if (look.kind == LOOK_ALL)
        AllFace(face);
    if (look.kind != LOOK_ICON)
        return;
    for (int k = 0; k < ICON_SIZE * ICON_SIZE; k++)
    {
        int tile = k / 64, in = k % 64;
        int x = (tile % 6) * 8 + ((in & 1) | ((in >> 1) & 2) | ((in >> 2) & 4));
        int y = (tile / 6) * 8 + (((in >> 1) & 1) | ((in >> 2) & 2) | ((in >> 3) & 4));
        u8 *p = s_icon + (y * ICON_SIZE + x) * 3;
        u16 v = look.hasIcon ? look.icon[k] : 0;
        if (!look.hasIcon)
            p[0] = TRACK.r, p[1] = TRACK.g, p[2] = TRACK.b;
        else
        {
            p[0] = (u8)(((v >> 11) & 0x1F) * 255 / 31);
            p[1] = (u8)(((v >> 5) & 0x3F) * 255 / 63);
            p[2] = (u8)((v & 0x1F) * 255 / 31);
        }
    }
    for (int y = 0; y < PLATE_ICON; y++)
    {
        // Each output pixel is a quarter or three quarters of the way between two of the icon's.
        int sy0 = (y - 1) >> 1, sy1 = sy0 + 1, wy1 = (y & 1) ? 64 : 192;
        sy0 = sy0 < 0 ? 0 : sy0, sy1 = sy1 > ICON_SIZE - 1 ? ICON_SIZE - 1 : sy1;
        for (int x = 0; x < PLATE_ICON; x++)
        {
            int cover = s_iconCover[y * PLATE_ICON + x];
            if (cover == 0)
                continue;
            int sx0 = (x - 1) >> 1, sx1 = sx0 + 1, wx1 = (x & 1) ? 64 : 192;
            sx0 = sx0 < 0 ? 0 : sx0, sx1 = sx1 > ICON_SIZE - 1 ? ICON_SIZE - 1 : sx1;
            const u8 *p00 = s_icon + (sy0 * ICON_SIZE + sx0) * 3, *p10 = s_icon + (sy0 * ICON_SIZE + sx1) * 3;
            const u8 *p01 = s_icon + (sy1 * ICON_SIZE + sx0) * 3, *p11 = s_icon + (sy1 * ICON_SIZE + sx1) * 3;
            u8 *out = FACE_AT(face, x + ICON_INSET, y + ICON_INSET);
            for (int ch = 0; ch < 3; ch++)          // (the icon is RGB, the face BGR)
            {
                int top = p00[ch] * (256 - wx1) + p10[ch] * wx1, bottom = p01[ch] * (256 - wx1) + p11[ch] * wx1;
                int value = (top * (256 - wy1) + bottom * wy1 + 32768) >> 16;
                u8 *o = out + 2 - ch;
                *o = (u8)(*o + (value - *o) * cover / 255);
            }
        }
    }
}

// Two texels (BGRA in a word, the colours times the cover) mixed, f of 256 of the way from a to b:
// two channels at a time.
static inline u32 Mix4(u32 a, u32 b, int f)
{
    u32 rb = (((a & 0x00FF00FF) * (u32)(256 - f) + (b & 0x00FF00FF) * (u32)f) >> 8) & 0x00FF00FF;
    u32 ga = (((a >> 8) & 0x00FF00FF) * (u32)(256 - f) + ((b >> 8) & 0x00FF00FF) * (u32)f) & 0xFF00FF00;
    return rb | ga;
}

// Where a 16.16 position t falls on the picture's columns or rows: the two lines either side (kept
// inside the picture) and their weights (0-256; 0 past its edge, which is see-through). False if
// it's off the picture.
static inline bool Between(int t, int *a0, int *a1, int *w0, int *w1)
{
    const int last = PLATE_SIZE - 1;
    int i = t >> 16, f = (t >> 8) & 255;
    if (i < -1 || i > last)
        return false;
    *w0 = i >= 0 ? 256 - f : 0, *w1 = i < last ? f : 0;
    *a0 = i >= 0 ? i : 0, *a1 = i < last ? i + 1 : last;
    return true;
}

// One pixel of a face: the four texels around it (columns c0 and c1, weighted wu0 and wu1; rows at
// byte r0 and r1 in them, weighted wv0 and wv1), lit by light (0-256), over the pixel out (BGR).
// False if the face doesn't cover it.
static inline bool Blend(const u8 *c0, const u8 *c1, int wu0, int wu1, int r0, int r1, int wv0, int wv1, int light, u8 *out)
{
    const u8 *p00 = c0 + r0, *p01 = c0 + r1, *p10 = c1 + r0, *p11 = c1 + r1;
    int w00 = wu0 * wv0, w01 = wu0 * wv1, w10 = wu1 * wv0, w11 = wu1 * wv1;
    int cover = (p00[3] * w00 + p01[3] * w01 + p10[3] * w10 + p11[3] * w11) >> 16;
    if (cover == 0)
        return false;
    if (cover >= 255)
        for (int ch = 0; ch < 3; ch++)              // (inside the plate: nothing shows through)
        {
            int value = (((p00[ch] * w00 + p01[ch] * w01 + p10[ch] * w10 + p11[ch] * w11) >> 16) * light) >> 8;
            out[ch] = (u8)(value > 255 ? 255 : value);
        }
    else
        for (int ch = 0; ch < 3; ch++)
        {
            int value = ((((p00[ch] * w00 + p01[ch] * w01 + p10[ch] * w10 + p11[ch] * w11) >> 16) * light) >> 8) +
                        out[ch] * (255 - cover) / 255;
            out[ch] = (u8)(value > 255 ? 255 : value);
        }
    return true;
}

// Column x of the area has cube pixels in rows first to end (exclusive).
static inline void SpanRange(int x, int first, int end)
{
    if (first < s_turnSpan[x][0])
        s_turnSpan[x][0] = (s16)first;
    if (end > s_turnSpan[x][1])
        s_turnSpan[x][1] = (s16)end;
}

// A face onto s_turnImage: its picture tex, its edge where the picture starts (along the turn) at
// t0 across the screen and z0 away from the eye, where it ends at t1, z1 (the cube's coordinates,
// from its centre), its other two edges half either side of the line it turns about; lit by
// light (0-256). Nothing if it's seen edge-on or from behind. Drawn a column at a time either way.
static void TurnFace(const u8 *tex, float t0, float z0, float t1, float z1, float half, int light)
{
    const float eye = TURN_EYE * PLATE_SIZE, centre = TURN_BOX / 2.0f, size = PLATE_SIZE;
    float e0 = eye + half + z0, dz = z1 - z0, dt = t1 - t0;
    float a0 = centre + t0 * eye / e0, a1 = centre + t1 * eye / (eye + half + z1);
    if (a1 - a0 < 0.5f)
        return;
    int from = (int)a0 - 1, to = (int)a1 + 2;
    from = from < 0 ? 0 : from, to = to > TURN_BOX ? TURN_BOX : to;
    // Line `line` (a column for a sideways turn, a row for a row turn) of the screen: where it is on
    // the face along the turn, where across it its first pixel is and how far apart they are, and
    // the pixels across the line the face can cover (lo to hi).
#define LINE_ON_FACE(line, ok, along16, across0, step, lo, hi)                                             \
    {                                                                                                     \
        float p_ = (line) + 0.5f - centre, den_ = eye * dt - p_ * dz;                                     \
        ok = Abs(den_) >= 1e-6f;                                                                          \
        if (ok)                                                                                           \
        {                                                                                                 \
            float along_ = (p_ * e0 - eye * t0) / den_, scale_ = eye / (e0 + along_ * dz);                \
            float edge_ = centre - half * scale_, length_ = 2 * half * scale_, perPixel_ = size / length_; \
            along16 = Fixed(along_ * size - 0.5f);                                                        \
            across0 = Fixed((0.5f - edge_) * perPixel_ - 0.5f);                                           \
            step = Fixed(perPixel_) - Fixed(0);                                                           \
            lo = (int)edge_ - 1, hi = (int)(edge_ + length_) + 2;                                         \
            lo = lo < 0 ? 0 : lo, hi = hi > TURN_BOX ? TURN_BOX : hi;                                     \
        }                                                                                                 \
    }
    if (!s_turnRow)
    {
        // Sideways: a column is a column of the picture; down it the picture's rows go by evenly.
        for (int x = from; x < to; x++)
        {
            bool ok;
            int along = 0, across = 0, step = 0, lo = 0, hi = 0;
            LINE_ON_FACE(x, ok, along, across, step, lo, hi);
            if (!ok)
                continue;
            // The face's column here: its two nearest columns mixed (see-through past its sides),
            // with a see-through texel above and below it. Then each pixel only mixes two of those.
            int iu = along >> 16, fu = (along >> 8) & 255;
            if (iu < -1 || iu > PLATE_SIZE - 1)
                continue;
            const u32 *c0 = iu >= 0 ? (const u32 *)(tex + iu * (PLATE_SIZE * 4)) : NULL;
            const u32 *c1 = iu < PLATE_SIZE - 1 ? (const u32 *)(tex + (iu + 1) * (PLATE_SIZE * 4)) : NULL;
            for (int k = 0; k < PLATE_SIZE; k++)
                s_column[k + 1] = Mix4(c0 != NULL ? c0[k] : 0, c1 != NULL ? c1[k] : 0, fu);
            s_column[0] = s_column[PLATE_SIZE + 1] = 0;
            int first = TURN_BOX, end = 0;
            across += lo * step;
            u8 *out = TURN_AT(x, lo);
            for (int y = lo; y < hi; y++, across += step, out -= 3)
            {
                int iv = across >> 16;
                if (iv < -1 || iv > PLATE_SIZE - 1)
                    continue;
                u32 texel = Mix4(s_column[iv + 1], s_column[iv + 2], (across >> 8) & 255);
                int cover = (int)(texel >> 24);
                if (cover == 0)
                    continue;
                if (light < 256)                    // turned away from the light
                    texel = ((((texel & 0x00FF00FF) * (u32)light) >> 8) & 0x00FF00FF) |
                            ((((texel >> 8) & 0xFF) * (u32)light) & 0xFF00);
                if (cover >= 255)
                    out[0] = (u8)texel, out[1] = (u8)(texel >> 8), out[2] = (u8)(texel >> 16);
                else
                {
                    int show = 255 - cover;
                    out[0] = (u8)((texel & 0xFF) + out[0] * show / 255);
                    out[1] = (u8)(((texel >> 8) & 0xFF) + out[1] * show / 255);
                    out[2] = (u8)(((texel >> 16) & 0xFF) + out[2] * show / 255);
                }
                first = y < first ? y : first;
                end = y + 1;
            }
            SpanRange(x, first, end);
        }
        return;
    }
    // A row turn: each row is a row of the picture; across it the picture's columns go by evenly.
    // Worked out for each row first, then drawn a column at a time.
    int left = TURN_BOX, right = 0;
    for (int y = from; y < to; y++)
    {
        bool ok;
        int along = 0, lo = 0, hi = 0, v0, v1;
        LINE_ON_FACE(y, ok, along, s_rowAcross[y], s_rowStep[y], lo, hi);
        s_rowOn[y] = ok && Between(along, &v0, &v1, &s_rowWv0[y], &s_rowWv1[y]);
        if (!s_rowOn[y])
            continue;
        s_rowV0[y] = v0 * 4, s_rowV1[y] = v1 * 4;
        left = lo < left ? lo : left, right = hi > right ? hi : right;
    }
    for (int x = left; x < right; x++)
    {
        int first = TURN_BOX, end = 0;
        u8 *out = TURN_AT(x, from);
        for (int y = from; y < to; y++, out -= 3)
        {
            int u0, u1, wu0, wu1;
            if (!s_rowOn[y] || !Between(s_rowAcross[y] + x * s_rowStep[y], &u0, &u1, &wu0, &wu1))
                continue;
            if (Blend(tex + u0 * (PLATE_SIZE * 4), tex + u1 * (PLATE_SIZE * 4), wu0, wu1, s_rowV0[y], s_rowV1[y],
                      s_rowWv0[y], s_rowWv1[y], light, out))
            {
                first = y < first ? y : first;
                end = y + 1;
            }
        }
        SpanRange(x, first, end);
    }
#undef LINE_ON_FACE
}

// The cube at s_turnMs into the turn (still at TURN_MS), over the page, in s_turnImage, with the
// little cube in front of it.
static void MakeTurn(void)
{
    Canvas page = { s_top, HERO_MARGIN, HERO_WIDTH, 0, SCREEN_HEIGHT };
    for (int x = 0; x < TURN_BOX; x++)
    {
        memcpy(s_turnImage + x * TURN_COLUMN, At(&page, TURN_X + x, TURN_Y + TURN_BOX - 1), TURN_COLUMN);
        s_turnSpan[x][0] = TURN_BOX, s_turnSpan[x][1] = 0;
    }
    float t = (float)s_turnMs / TURN_MS;
    t = t * t * (3 - 2 * t);                            // eased in and out
    const float quarter = 1.5707963f, angle = t * quarter;
    float half = PLATE_SIZE / 2.0f * (1 - TURN_SHRINK * Cos(2 * angle - quarter));
    for (int f = 0; f < 2; f++)
    {
        // The face going away turns from facing the eye; the one coming round, to it. Its edges
        // (where its picture starts and ends along the turn), turned.
        float turn = s_turnSign * (f == 0 ? angle : angle - quarter), facing = Cos(turn), side = Sin(turn);
        if (facing < 0.02f)
            continue;
        TurnFace(s_faceTex[f == 0 ? s_faceNew ^ 1 : s_faceNew], -half * facing - half * side, half * side - half * facing,
                 half * facing - half * side, -half * side - half * facing, half, (int)(102 + 154 * facing));
    }
    // The little cube at the plate's corner, in front.
    for (int y = 0; y < CORNER_H; y++)
        for (int x = 0; x < CORNER_W; x++)
        {
            const u8 *s = s_corner + (y * CORNER_W + x) * 4;
            if (s[3] == 0)
                continue;
            int tx = CORNER_LEFT - TURN_X + x, ty = CORNER_TOP - TURN_Y + y;
            u8 *out = TURN_AT(tx, ty);
            for (int ch = 0; ch < 3; ch++)          // (s is RGB, out BGR)
                out[2 - ch] = (u8)(out[2 - ch] + (s[ch] - out[2 - ch]) * s[3] / 255);
            SpanRange(tx, ty, ty + 1);
        }
    s_turnDrawnMs = s_turnMs;
}

// The cube's picture for position selected, still or at s_turnMs into the turn.
static void UpdateTurn(int selected)
{
    if (s_turnTo != selected)           // not shown yet (Animate runs only with games)
    {
        s_turnTo = selected;
        s_faceToBuild = false;
        BuildFace(s_faceNew, selected);
        s_turnMs = TURN_MS;
        s_turnDrawnMs = -1;
    }
    if (s_turnDrawnMs != s_turnMs)
        MakeTurn();
}

// The cube's pixels of s_turnImage at the icon's depth: a column at a time, copied as they are by an
// app with theme API 7 (Draw_Pixels), else turned into RGB for Draw_Image.
static void ShowTurn(void)
{
    static u8 rgb[TURN_COLUMN];
    Draw_Depth(DEPTH_ICON);
    for (int x = 0; x < TURN_BOX; x++)
    {
        int from = s_turnSpan[x][0], to = s_turnSpan[x][1];
        if (from >= to)
            continue;
        if (HasIdleImages())
            API_FIELD(Draw_Pixels)(GFX_TOP, TURN_X + x, TURN_Y + from, 1, to - from, TURN_AT(x, to - 1), TURN_COLUMN);
        else
        {
            const u8 *p = TURN_AT(x, from);
            for (int k = 0; k < to - from; k++, p -= 3)
                rgb[k * 3] = p[2], rgb[k * 3 + 1] = p[1], rgb[k * 3 + 2] = p[0];
            Draw_Image(GFX_TOP, TURN_X + x, TURN_Y + from, 1, to - from, rgb);
        }
    }
    Draw_Depth(DEPTH_PAGE);
}

// The page back over the plate's area, at its own depth, before the cube is drawn again in a
// drawIdle frame (theme API 7 only).
static void PutPageBack(void)
{
    Canvas page = { s_top, HERO_MARGIN, HERO_WIDTH, 0, SCREEN_HEIGHT };
    Draw_Depth(DEPTH_PAGE);
    API_FIELD(Draw_Pixels)(GFX_TOP, 0, TURN_Y, AREA_RIGHT, TURN_BOX, At(&page, 0, TURN_Y + TURN_BOX - 1), COLUMN);
}

// "?" on the plate of a game without an icon ("All N" on Home's All), once it's still.
static void PlateMark(int selected)
{
    if (s_turnMs < TURN_MS)
        return;
    PlateLook look = LookOf(selected);
    if (look.kind == LOOK_ICON && !look.hasIcon)
        TextCentred(GFX_TOP, PLATE_X, PLATE_SIZE, PLATE_Y + PLATE_SIZE / 2 - 7, 1, SOFT, "?");
    else if (look.kind == LOOK_ALL)
    {
        char text[16];
        snprintf(text, sizeof(text), "All %d", g_gameCount);
        TextCentred(GFX_TOP, PLATE_X, PLATE_SIZE, PLATE_Y + ALL_TEXT_Y, 1, WHITE, text);
    }
}

// The plate (the cube, still or turning) with position selected's icon, at the icon's depth.
static void DrawPlate(int selected)
{
    UpdateTurn(selected);
    ShowTurn();
    PlateMark(selected);
}

// Starts a turn when another position is chosen; true while turning.
//
// The two frames after another game is chosen redraw both screens whole (its name, its stats), and
// can take longer than a frame: the cube waits at its start meanwhile (the same picture as the plate
// had, so nothing is worked out for it) and turns from the next frame, so no step of it is late.
#define LIB_COLS        5               // the Library's grid: games across,
#define LIB_ROWS        3               // and rows shown

static int s_shownSection;              // the section s_shown was chosen in

static bool Animate(int position, int ms)
{
    int selected = PlateKey(position), section = Section();
    if (selected != s_shown)
    {
        if (s_faceToBuild)              // (chosen again before the last one's face was built)
        {
            BuildFace(s_faceNew, s_turnTo);
            s_faceToBuild = false;
        }
        // (Another section, or a game found after none: the plate just changes.)
        if (s_shown >= 0 && s_turnTo == s_shown && section == s_shownSection && KeyKind(selected) == KeyKind(s_shown))
        {
            // The face shown (or coming round) goes away; the new one is built on the other. A still
            // plate's picture is the turn's start. Down the store's list it turns up; in the
            // Library's grid, a row up or down like the card's.
            int kind = KeyKind(selected), step = KeyOrder(selected) - KeyOrder(s_shown);
            s_turnSign = step > 0 ? 1 : -1;
            s_turnRow = kind == KIND_STORE || (g_picking && step % (kind == KIND_LIBRARY ? LIB_COLS : CARD_COLUMNS) == 0);
            s_faceNew ^= 1;
            s_turnDrawnMs = s_turnMs >= TURN_MS && s_turnDrawnMs == TURN_MS ? 0 : -1;
            s_turnMs = 0;
            s_turnHold = 1;
            s_faceToBuild = true;       // in the next frame: this one redraws both screens
        }
        else
        {
            s_turnMs = TURN_MS;
            s_turnDrawnMs = -1;
            BuildFace(s_faceNew, selected);
            s_faceToBuild = false;
        }
        s_turnTo = selected;
        s_shown = selected;
        s_shownSection = section;
        return true;
    }
    if (s_faceToBuild)
    {
        BuildFace(s_faceNew, s_turnTo);
        s_faceToBuild = false;
    }
    if (s_turnMs >= TURN_MS)
        return false;
    if (s_turnHold > 0)
    {
        s_turnHold--;
        return false;
    }
    if (s_turnMs == 0 && ms > 17)
        ms = 17;                        // (the first step: one frame's worth, whatever the frames before took)
    s_turnMs = s_turnMs + ms < TURN_MS ? s_turnMs + ms : TURN_MS;
    // An app that shows its pictures in drawIdle's frames (theme API 7) only redraws the plate's area
    // (DrawIdle, this frame and the next: both buffers); older ones redraw the whole top screen.
    if (HasIdleImages() && s_plateShown)
    {
        s_idleLeft = 2;
        return false;
    }
    return true;
}

// The little cube's picture, with how much of each pixel it covers: drawn once on black and once on
// white (in scratch canvases), the difference says.
static void MakeCorner(u8 *scratch)
{
    u8 *black = scratch, *white = scratch + CORNER_W * COLUMN;
    memset(black, 0, CORNER_W * COLUMN);
    memset(white, 255, CORNER_W * COLUMN);
    Canvas onBlack = { black, -CORNER_LEFT, CORNER_W, 0, SCREEN_HEIGHT };
    Canvas onWhite = { white, -CORNER_LEFT, CORNER_W, 0, SCREEN_HEIGHT };
    Cube(&onBlack, CORNER_X, CORNER_Y, CORNER_SIZE, 3, 235);
    Cube(&onWhite, CORNER_X, CORNER_Y, CORNER_SIZE, 3, 235);
    for (int y = 0; y < CORNER_H; y++)
        for (int x = 0; x < CORNER_W; x++)
        {
            const u8 *b = At(&onBlack, CORNER_LEFT + x, CORNER_TOP + y), *w = At(&onWhite, CORNER_LEFT + x, CORNER_TOP + y);
            int cover = 255 - ((w[0] - b[0]) + (w[1] - b[1]) + (w[2] - b[2])) / 3;
            u8 *s = s_corner + (y * CORNER_W + x) * 4;
            cover = cover < 0 ? 0 : cover > 255 ? 255 : cover;
            s[3] = (u8)cover;
            for (int ch = 0; ch < 3; ch++)             // (b is BGR)
            {
                int value = cover > 0 ? b[2 - ch] * 255 / cover : 0;
                s[ch] = (u8)(value > 255 ? 255 : value);
            }
        }
}

static void MakeTop(void)
{
    Canvas c = { s_top, HERO_MARGIN, HERO_WIDTH, 0, SCREEN_HEIGHT };
    CanvasBackground(&c);
    Glow(&c, PLATE_X + PLATE_SIZE / 2, PLATE_Y + 70, 92, INDIGO, 110);
    // A few small cubes drifting in empty space.
    const float dust[][3] = { { 30, 204, 4 }, { 104, 210, 3.5f }, { 8, 50, 3 } };
    for (unsigned i = 0; i < sizeof(dust) / sizeof(dust[0]); i++)
    {
        Glow(&c, dust[i][0], dust[i][1], dust[i][2] * 2.4f, INDIGO, 70);
        Cube(&c, dust[i][0], dust[i][1], dust[i][2], 1, 150);
    }
    Glass(&c, INFO_X - 4, STATS_Y, INFO_RIGHT + 2, STATS_Y + STATS_H, 8, INDIGO, 34, 90, true, false);
    Glass(&c, INFO_X - 4, RECENT_Y, INFO_RIGHT + 2, RECENT_Y + RECENT_H, 8, INDIGO, 34, 90, true, false);
    PromptPill(&c, 8, TAB_Y, "X", "Settings", false, false);

    // The plate under the icon: drawn on the page to keep its look in s_plateTex, then taken off
    // again (the page keeps what's under it; s_turnImage holds that meanwhile).
    u8 *under = s_turnImage;
    for (int y = 0; y < PLATE_SIZE; y++)
        for (int x = 0; x < PLATE_SIZE; x++)
            memcpy(under + (y * PLATE_SIZE + x) * 3, At(&c, PLATE_X + x, PLATE_Y + y), 3);
    Glass(&c, PLATE_X, PLATE_Y, PLATE_X + PLATE_SIZE, PLATE_Y + PLATE_SIZE, PLATE_RADIUS, INDIGO, 70, 130, true, false);
    const Color shade = { 0, 0, 0 };
    for (int x = PLATE_X + 4; x < PLATE_X + PLATE_SIZE - 4; x++)
        for (int y = PLATE_Y + 4; y < PLATE_Y + PLATE_SIZE - 4; y++)
        {
            float d = BoxDistance(x + 0.5f, y + 0.5f, PLATE_X + 6, PLATE_Y + 6, PLATE_X + PLATE_SIZE - 6,
                                  PLATE_Y + PLATE_SIZE - 6, 11);
            float ring = Clamp01(0.5f - d) - Clamp01(0.5f - (d + 2.0f));
            Mix(At(&c, x, y), shade, (int)(90 * ring));
        }
    for (int y = 0; y < PLATE_SIZE; y++)
        for (int x = 0; x < PLATE_SIZE; x++)
        {
            u8 *p = At(&c, PLATE_X + x, PLATE_Y + y), *keep = FACE_AT(s_plateTex, x, y);
            float cover = Clamp01(0.5f - BoxDistance(x + 0.5f, y + 0.5f, 0, 0, PLATE_SIZE, PLATE_SIZE, PLATE_RADIUS));
            for (int ch = 0; ch < 3; ch++)              // (both BGR)
                keep[ch] = (u8)(p[ch] * cover + 0.5f);
            keep[3] = (u8)(255 * cover + 0.5f);
            memcpy(p, under + (y * PLATE_SIZE + x) * 3, 3);
        }
    for (int y = 0; y < PLATE_ICON; y++)
        for (int x = 0; x < PLATE_ICON; x++)
            s_iconCover[y * PLATE_ICON + x] =
                (u8)(255 * Clamp01(0.5f - BoxDistance(x + 0.5f, y + 0.5f, 0, 0, PLATE_ICON, PLATE_ICON, ICON_RADIUS)) + 0.5f);
    MakeCorner(s_turnImage);
    s_turnTo = -1;                      // (the faces are built from the plate: again)
    s_turnDrawnMs = -1;                 // (s_turnImage was used)
    s_topReady = true;
}

// Two rows with a bar each: label, "done / total".
static void StatRows(int y, const char *label1, int done1, int total1, Color color1,
                     const char *label2, int done2, int total2, Color color2)
{
    char text[32];
    const int x = INFO_X + 6, right = INFO_RIGHT - 8, w = right - x;
    Draw_Text(GFX_TOP, x, y + 5, 1, SOFT, label1, 0);
    snprintf(text, sizeof(text), "%d / %d", done1, total1);
    TextRight(GFX_TOP, right, y + 5, 1, WHITE, text);
    Bar(GFX_TOP, x, y + 20, w, 5, done1, total1, color1);
    Draw_Text(GFX_TOP, x, y + 31, 1, SOFT, label2, 0);
    snprintf(text, sizeof(text), "%d / %d", done2, total2);
    TextRight(GFX_TOP, right, y + 31, 1, memcmp(&color2, &GOLD, sizeof(Color)) == 0 ? GOLD : WHITE, text);
    Bar(GFX_TOP, x, y + 46, w, 5, done2, total2, color2);
}

// The name centred on the screen above the plate and the panels (and above the turning cube's
// area): large if it fits, else smaller, cut with "..." if it still doesn't.
static void DrawName(const char *name, Color color)
{
    _Static_assert(TITLE_Y + 2 * LINE_H <= TURN_Y, "the name stays out of the turning cube's area");
    const int x = (TOP_WIDTH - TITLE_W) / 2;
    if (Draw_TextWidth(name, 2) <= TITLE_W)
        TextCentred(GFX_TOP, x, TITLE_W, TITLE_Y, 2, color, name);
    else
    {
        char cut[96];
        Ui_Ellipsize(cut, sizeof(cut), name, TITLE_W);
        TextCentred(GFX_TOP, x, TITLE_W, TITLE_Y + LINE_H / 2, 1, color, cut);
    }
}

static void DrawRecent(void)
{
    char text[96], points[16];
    const int x = INFO_X + 6, right = INFO_RIGHT - 8, y = RECENT_Y;
    Draw_Text(GFX_TOP, x, y + 5, 1, SOFT, "Recently unlocked", 0);
    if (g_recentCount == 0)
        Draw_Text(GFX_TOP, x, y + 24, 1, DIM, "None yet", 0);
    for (int k = 0; k < g_recentCount && k < 2; k++)
    {
        int i = g_recent[k], ry = y + 21 + 19 * k;
        Draw_TrophyScaled(GFX_TOP, x, ry, 16, Icon(i, true));
        snprintf(points, sizeof(points), "%u pts", g_points[i]);
        int pw = Draw_TextWidth(points, 1);
        TextRight(GFX_TOP, right, ry + 2, 1, GOLD, points);
        Ui_Ellipsize(text, sizeof(text), g_names[i], right - pw - 8 - (x + 22));
        Draw_Text(GFX_TOP, x + 22, ry + 2, 1, WHITE, text, 0);
    }
}

static void DrawArrow(int cx, int cy, int dir)
{
    for (int dy = -7; dy <= 7; dy++)
    {
        int w = 7 - (dy < 0 ? -dy : dy) + 1;
        Draw_Rect(GFX_TOP, dir < 0 ? cx - w / 2 - 2 + (7 - w) / 2 : cx - 3, cy + dy, w, 1, LAVENDER);
    }
}

// With a game open: arrows to the games either side (key: what the plate shows). With the
// sections, Left and Right go along Home's games, or the Library's in its order.
static void DrawArrows(int key)
{
    if (g_picking)
        return;
    bool left = key > 0, right = key < g_gameCount - 1;
    if (Sections())
    {
        int k = API_FIELD(g_librarySelected);
        left = right = false;
        if (KeyKind(key) == KIND_POSITION && Section() == SECTION_HOME)
            left = key > 0, right = key < HomeGames() - 1;
        else if (KeyKind(key) == KIND_LIBRARY)
            left = k > 0, right = k < API_FIELD(g_libraryCount) - 1;
    }
    if (left)
        DrawArrow(7, PLATE_Y + PLATE_SIZE / 2, -1);
    if (right)
        DrawArrow(TOP_WIDTH - 6, PLATE_Y + PLATE_SIZE / 2, 1);
}

static void DrawTopBackground(int heroLevel)
{
    (void)heroLevel;
    TellApp();
    if (!s_topReady)
        MakeTop();
    Draw_Hero(s_top, 256, DEPTH_PAGE);
}

// Under the panels (out of the turning cube's area): when game (an index in g_games) was last played,
// and how long it's been played when the app knows (theme API 13), in one line: there's room for
// one only.
#define PLAYED_Y        (RECENT_Y + RECENT_H + 7)
static void DrawLastPlayed(int game)
{
    char when[32], played[32] = "", text[80], line[80];
    _Static_assert(PLAYED_Y + LINE_H <= TAB_Y, "the line stays above the Settings prompt");
    API_FIELD(Ui_LastPlayed)(game, when, sizeof(when));
    if (HasPlayTime())
        API_FIELD(Ui_PlayTime)(game, played, sizeof(played));
    if (played[0] == '\0' || strcmp(played, "None yet") == 0)
        snprintf(text, sizeof(text), "Last played: %s", when);
    else
    {
        // "Played 12 h 30 min, last today" (the app's words start with a capital).
        if (played[0] == 'U')
            played[0] = 'u';            // "Under a minute"
        if (strcmp(when, "Today") == 0 || strcmp(when, "Yesterday") == 0)
            when[0] += 'a' - 'A';
        if (strcmp(when, "Not yet") == 0)
            snprintf(text, sizeof(text), "Played %s", played);
        else
            snprintf(text, sizeof(text), "Played %s, last %s", played, when);
    }
    Ui_Ellipsize(line, sizeof(line), text, INFO_RIGHT - 8 - (INFO_X + 6));
    Draw_Text(GFX_TOP, INFO_X + 6, PLAYED_Y, 1, DIM, line, 0);
}

// A label on the left of a panel's line, its value on the right.
static void PanelLine(int y, const char *label, const char *value)
{
    Draw_Text(GFX_TOP, INFO_X + 6, y, 1, SOFT, label, 0);
    TextRight(GFX_TOP, INFO_RIGHT - 8, y, 1, WHITE, value);
}

// Home's last position, every game: all games' totals (it opens the Library).
static void DrawAllTop(void)
{
    char text[64];
    UiTotals t;
    int  notStarted = 0;
    Ui_Totals(&t);
    for (int i = 0; i < g_gameCount; i++)
        notStarted += g_games[i].unlocked == 0;
    DrawName("All games", WHITE);
    StatRows(STATS_Y, "All achievements", t.unlocked, t.total, LAVENDER, "All points", t.earned, t.points, GOLD);
    snprintf(text, sizeof(text), "%d of %d", t.complete, g_gameCount);
    PanelLine(RECENT_Y + 5, "Games complete", text);
    snprintf(text, sizeof(text), "%d of %d", notStarted, g_gameCount);
    PanelLine(RECENT_Y + 22, "Not started", text);
    snprintf(text, sizeof(text), "Home shows the %d played last.", HomeGames());
    Draw_Text(GFX_TOP, INFO_X + 6, RECENT_Y + 39, 1, DIM, text, 0);
}

static void DrawTop(int selected, int heroLevel)
{
    char text[96];
    (void)heroLevel;
    s_plateShown = true;
    ReadClock();
    Draw_Depth(DEPTH_PAGE);
    DrawStatus();
    DrawVersion();
    PromptText(GFX_TOP, 8, TAB_Y, "X", "Settings", false);
    DrawPlate(PlateKey(selected));

    if (g_gameCount == 0)
    {
        DrawName("No games yet", DIM);
        Draw_Text(GFX_TOP, INFO_X + 6, STATS_Y + 8, 1, SOFT, "No games with achievements", 0);
        Draw_Text(GFX_TOP, INFO_X + 6, STATS_Y + 24, 1, SOFT, "were found on the SD card.", 0);
        return;
    }
    if (IsAll(selected))
    {
        DrawAllTop();
        return;
    }
    const Game *g = PositionGame(selected);
    if (g == NULL)
    {
        // An empty block: every game's totals.
        UiTotals t;
        Ui_Totals(&t);
        DrawName("Empty block", DIM);
        StatRows(STATS_Y, "All achievements", t.unlocked, t.total, LAVENDER, "All points", t.earned, t.points, GOLD);
        Draw_Text(GFX_TOP, INFO_X + 6, RECENT_Y + 5, 1, SOFT, "Games complete", 0);
        snprintf(text, sizeof(text), "%d of %d", t.complete, g_gameCount);
        TextRight(GFX_TOP, INFO_RIGHT - 8, RECENT_Y + 5, 1, WHITE, text);
        Draw_Text(GFX_TOP, INFO_X + 6, RECENT_Y + 24, 1, DIM, "Nothing is saved in this block.", 0);
        return;
    }
    DrawArrows(selected);

    if (Ui_IsStore(selected))
    {
        int count = Store_Count();
        DrawName("Store", WHITE);
        DrawCoins(GFX_TOP, INFO_X + 6, STATS_Y + 8, WHITE, true);
        if (count > 0)
            snprintf(text, sizeof(text), "%d of %d items bought", Store_OwnedCount(), count);
        else
            snprintf(text, sizeof(text), "Nothing for sale yet");
        Draw_Text(GFX_TOP, INFO_X + 6, STATS_Y + 30, 1, SOFT, text, 0);
        snprintf(text, sizeof(text), "Achievements earn %d Play Coins for every %d points.", REWARD_COINS, REWARD_POINTS);
        Ui_DrawWrapped(GFX_TOP, INFO_X + 6, RECENT_Y + 8, INFO_RIGHT - 8 - (INFO_X + 6), LINE_H + 4, SOFT, text, 3);
        return;
    }
    DrawName(g->title, WHITE);
    StatRows(STATS_Y, "Achievements", g->unlocked, g->total, LAVENDER, "Points", g->earned, g->points, GOLD);
    DrawRecent();
    if (Sections())
        DrawLastPlayed(selected);
}

// A frame where the app redraws nothing: the plate's area only, while the cube turns (and once
// more after: both buffers): the page put back there at its own depth, then the cube in front.
static bool DrawIdle(void)
{
    if (s_idleLeft <= 0 || !s_plateShown || !HasIdleImages())
        return false;
    s_idleLeft--;
    UpdateTurn(s_turnTo);
    for (int eye = 0; eye < Draw_Eyes(); eye++)
    {
        Draw_Eye(eye);
        PutPageBack();
        ShowTurn();
        Draw_Depth(DEPTH_PAGE);
        DrawArrows(s_turnTo);
        PlateMark(s_turnTo);
    }
    Draw_Eye(0);
    return true;
}

// ---- The bottom screen

static void DrawTabs(Canvas *c)
{
    for (int side = TAB_LEFT; side <= TAB_RIGHT; side++)
        if (g_tabs[side].key != 0)
            PromptPill(c, side == TAB_LEFT ? 8 : BOTTOM_WIDTH - 8, TAB_Y, g_tabs[side].button, g_tabs[side].label,
                       side == TAB_RIGHT, g_tabPressed == side);
}

static void DrawTabsText(void)
{
    for (int side = TAB_LEFT; side <= TAB_RIGHT; side++)
        if (g_tabs[side].key != 0)
            PromptText(GFX_BOTTOM, side == TAB_LEFT ? 8 : BOTTOM_WIDTH - 8, TAB_Y, g_tabs[side].button, g_tabs[side].label,
                       side == TAB_RIGHT);
}

// "5 / 97" between the prompts.
static void DrawPage(int n, int count)
{
    char text[24];
    snprintf(text, sizeof(text), "%d / %d", n, count);
    TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, TAB_Y + 3, 1, DIM, text);
}

static void DrawScrollbar(int scroll, int count)
{
    int content = count * ROW_PITCH, shown = LIST_ROWS * ROW_PITCH;
    if (content <= shown)
        return;
    const int x = BOTTOM_WIDTH - 8, y = LIST_TOP, h = shown - (ROW_PITCH - ROW_H);
    Draw_RoundRect(GFX_BOTTOM, x, y, 3, h, 1, TRACK);
    int thumb = h * shown / content, at = (h - thumb) * scroll / (content - shown);
    Draw_RoundRect(GFX_BOTTOM, x, y + at, 3, thumb < 8 ? 8 : thumb, 1, LAVENDER);
}

// Rows of glass for a list scrolled by scroll pixels, the selected one marked.
static void ListRows(Canvas *c, int count, int scroll, int selected)
{
    c->y0 = CLIP_TOP, c->y1 = CLIP_BOTTOM;
    int first = scroll / ROW_PITCH, y = LIST_TOP - scroll % ROW_PITCH;
    for (int i = first; i < count && y < CLIP_BOTTOM; i++, y += ROW_PITCH)
    {
        bool chosen = i == selected;
        Glass(c, ROW_X, y, ROW_X + ROW_W, y + ROW_H, 9, INDIGO, chosen ? 62 : 32, chosen ? 110 : 60, true, true);
        if (chosen)
            Selection(c, ROW_X, y, ROW_X + ROW_W, y + ROW_H, 9);
    }
    c->y0 = 0, c->y1 = SCREEN_HEIGHT;
}

// One achievement's row (its glass is already drawn).
static void DrawItem(int i, int y)
{
    char text[96], label[24];
    bool unlocked = g_unlocked[i];

    Draw_TrophyScaled(GFX_BOTTOM, ROW_X + 6, y + 6, 44, Icon(i, unlocked));
    snprintf(label, sizeof(label), "%u pts", g_points[i]);
    int bx = ROW_X + ROW_W - 8 - BadgeWidth(label);
    Badge(GFX_BOTTOM, bx, y + 6, label, unlocked ? GOLD : DIM);
    if (!unlocked && Measured(i, false, label, sizeof(label)))
    {
        bx -= BadgeWidth(label) + 4;
        Badge(GFX_BOTTOM, bx, y + 6, label, LAVENDER);
    }
    else if (!unlocked && PartsTotal(i) > 0)
    {
        snprintf(label, sizeof(label), "%d/%d", PartsDone(i), PartsTotal(i));
        bx -= BadgeWidth(label) + 4;
        Badge(GFX_BOTTOM, bx, y + 6, label, LAVENDER);
    }
    if (!unlocked && Missable(i))
    {
        bx -= BadgeWidth("Missable") + 4;
        Badge(GFX_BOTTOM, bx, y + 6, "Missable", MISSABLE);
    }
    Ui_Ellipsize(text, sizeof(text), g_names[i], bx - 6 - ROW_TEXT_X);
    Draw_Text(GFX_BOTTOM, ROW_TEXT_X, y + 6, 1, unlocked ? WHITE : SOFT, text, 0);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    Ui_DrawWrapped(GFX_BOTTOM, ROW_TEXT_X, y + 23, ROW_X + ROW_W - 8 - ROW_TEXT_X, LINE_H, unlocked ? SOFT : DIM, description, 2);
}

static void DrawList(int game, int scroll, bool loaded)
{
    char text[40];
    const Game *g = &g_games[game];
    Canvas c = BottomCanvas();
    ListRows(&c, g_count, scroll, g_selected);
    DrawTabs(&c);
    ShowBottom();

    snprintf(text, sizeof(text), "%d / %d unlocked", g->unlocked, g->total);
    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, text, 0);
    snprintf(text, sizeof(text), "%d / %d pts", g->earned, g->points);
    TextRight(GFX_BOTTOM, BOTTOM_WIDTH - 12, 5, 1, GOLD, text);
    if (g_count == 0)
    {
        if (loaded)
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 100, 1, SOFT, "No achievements for this game.");
    }
    else
    {
        Draw_ClipRows(CLIP_TOP, CLIP_BOTTOM);
        int first = scroll / ROW_PITCH, y = LIST_TOP - scroll % ROW_PITCH;
        for (int i = first; i < g_count && y < CLIP_BOTTOM; i++, y += ROW_PITCH)
            DrawItem(i, y);
        Draw_ClipRows(0, SCREEN_HEIGHT);
        DrawScrollbar(scroll, g_count);
        DrawPage(g_selected + 1, g_count);
    }
    DrawTabsText();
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
    Draw_Text(GFX_BOTTOM, x, y, 1, WHITE, text, 0);
    int top = y + line + 2, rows = (bottom - top) / line;
    if (rows < 1)
        return;
    PartsView v;
    bool more = PartsShown(i, parts, rows, top, line, &v);
    if (!more && v.lines > v.rows)
    {
        snprintf(text, sizeof(text), "%d-%d of %d", v.first + 1, v.first + v.count, parts);
        Draw_Text(GFX_BOTTOM, x + width - Draw_TextWidth(text, 1), y, 1, DIM, text, 0);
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
                  !last && API_FIELD(g_partDone)[part] ? GOOD : DIM, text, 0);
    }
}

static void DrawDetails(void)
{
    char text[40];
    int  i = g_selected;
    bool unlocked = g_unlocked[i];
    const int x = 8, y = LIST_TOP, w = BOTTOM_WIDTH - 16, h = CLIP_BOTTOM - LIST_TOP - 2;

    Canvas c = BottomCanvas();
    Glass(&c, x, y, x + w, y + h, 10, INDIGO, 40, 90, true, true);
    DrawTabs(&c);
    ShowBottom();

    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Achievement", 0);
    snprintf(text, sizeof(text), "%d of %d", i + 1, g_count);
    TextRight(GFX_BOTTOM, BOTTOM_WIDTH - 12, 5, 1, SOFT, text);

    Draw_TrophyIcon(GFX_BOTTOM, x + 10, y + 10, Icon(i, unlocked));
    int bx = x + 10 + ICON_SIZE + 12;
    int bw = Badge(GFX_BOTTOM, bx, y + 14, unlocked ? "Unlocked" : "Locked", unlocked ? GOOD : DIM);
    if (Missable(i))
        Badge(GFX_BOTTOM, bx + bw + 4, y + 14, "Missable", unlocked ? DIM : MISSABLE);
    snprintf(text, sizeof(text), "%u points", g_points[i]);
    Draw_Text(GFX_BOTTOM, bx, y + 36, 1, GOLD, text, 0);
    char measured[40];
    if (!unlocked && Measured(i, true, measured, sizeof(measured)))
    {
        snprintf(text, sizeof(text), "Progress: %s", measured);
        TextRight(GFX_BOTTOM, x + w - 10, y + 36, 1, LAVENDER, text);
    }
    int ty = Ui_DrawWrapped(GFX_BOTTOM, x + 10, y + 10 + ICON_SIZE + 10, w - 20, LINE_H + 4, WHITE, g_names[i], 3);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    int bottom = y + h - 8, room = (bottom - (ty + 4)) / (LINE_H + 3);
    ty = Ui_DrawWrapped(GFX_BOTTOM, x + 10, ty + 4, w - 20, LINE_H + 3, SOFT, description,
                        PartsTotal(i) > 0 && room > 3 ? 3 : room);
    if (PartsTotal(i) > 0)
        DrawParts(i, x + 10, ty + 6, w - 20, bottom);
    DrawTabsText();
}

// ---- Choosing a game: a memory card of blocks, 4 across and 2 down a page

static void BlockAt(int k, int *x, int *y)
{
    *x = 22 + 72 * (k % CARD_COLUMNS);
    *y = CARD_TOP + 20 + 84 * (k / CARD_COLUMNS);
}

// How each block looks (empty, a game; each chosen or not), worked out the first time it's needed: for
// each pixel of its box (the block and its selection's glow), what it adds over the card's glass and
// how much of the glass shows through, so a block is drawn without working the glass out again.
#define BLOCK_PAD       7
#define BLOCK_BOX       (BLOCK + 2 * BLOCK_PAD)
static u8   s_blockLook[4][BLOCK_BOX * BLOCK_BOX * 4];  // columns, top row first: BGR added, glass shown (0-255)
static bool s_blockLookMade[4];

// Look `look` (1: a game, 2: chosen) of a block size pixels square into out: drawn on black and on
// white (in s_turnImage, free meanwhile).
static void MakeLook(u8 *out, int size, int look)
{
    const int box = size + 2 * BLOCK_PAD;
    _Static_assert(BLOCK_BOX * COLUMN <= sizeof(s_turnImage), "s_turnImage holds a block's canvas");
    bool empty = !(look & 1), chosen = (look & 2) != 0;
    Canvas c = { s_turnImage, 0, box, 0, box };
    for (int pass = 0; pass < 2; pass++)
    {
        memset(s_turnImage, pass == 0 ? 0 : 255, box * COLUMN);
        Glass(&c, BLOCK_PAD, BLOCK_PAD, BLOCK_PAD + size, BLOCK_PAD + size, 9, INDIGO, chosen ? 80 : empty ? 22 : 45,
              chosen ? 140 : empty ? 45 : 70, !empty, true);
        if (chosen)
            Selection(&c, BLOCK_PAD, BLOCK_PAD, BLOCK_PAD + size, BLOCK_PAD + size, 9);
        for (int x = 0; x < box; x++)
            for (int y = 0; y < box; y++)
            {
                const u8 *p = At(&c, x, y);
                u8 *o = out + (x * box + y) * 4;
                if (pass == 0)
                    o[0] = p[0], o[1] = p[1], o[2] = p[2];
                else
                {
                    int shown = ((p[0] - o[0]) + (p[1] - o[1]) + (p[2] - o[2])) / 3;
                    o[3] = (u8)(shown < 0 ? 0 : shown > 255 ? 255 : shown);
                }
            }
    }
    s_turnDrawnMs = -1;                 // (s_turnImage was used)
}

// A block's look (box pixels square, its top left at x, y) over a panel of glass whose columns are
// all glassColumn there.
static void PutLook(Canvas *c, const u8 *s, int box, int x, int y, const u8 *glassColumn)
{
    for (int cx = 0; cx < box; cx++)
    {
        u8 *p = At(c, x + cx, y);
        const u8 *glass = glassColumn + (SCREEN_HEIGHT - 1 - y) * 3;
        for (int cy = 0; cy < box; cy++, p -= 3, glass -= 3, s += 4)
        {
            int shown = s[3];
            p[0] = (u8)(s[0] + glass[0] * shown / 255);
            p[1] = (u8)(s[1] + glass[1] * shown / 255);
            p[2] = (u8)(s[2] + glass[2] * shown / 255);
        }
    }
}

// Block k of the card's page, showing position i (chosen if it's selected), over the card's glass.
static void CardBlock(Canvas *c, int k, int i, int selected)
{
    int x, y;
    BlockAt(k, &x, &y);
    int look = (i == selected ? 2 : 0) + (PositionGame(i) != NULL || IsAll(i) ? 1 : 0);
    if (!s_blockLookMade[look])
    {
        MakeLook(s_blockLook[look], BLOCK, look);
        s_blockLookMade[look] = true;
    }
    PutLook(c, s_blockLook[look], BLOCK_BOX, x - BLOCK_PAD, y - BLOCK_PAD, s_cardColumn);
}

// Home's "All" in a block (or the Library's) size pixels square at x, y: nine small squares and
// "All N" under them.
static void AllMark(int x, int y, int size)
{
    char text[16];
    int cell = size * 8 / 60, gap = size * 4 / 60, w = 3 * cell + 2 * gap, left = x + (size - w) / 2, top = y + size * 7 / 60;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            Draw_RoundRect(GFX_BOTTOM, left + c * (cell + gap), top + r * (cell + gap), cell, cell, 2, r == 0 ? CUBE_TOP : LAVENDER);
    snprintf(text, sizeof(text), "All %d", g_gameCount);
    TextCentred(GFX_BOTTOM, x, size, top + w + 4, 1, WHITE, text);
}

static void DrawCard(int selected)
{
    char text[80];
    int positions = Ui_RowPositions(), page = selected / CARD_BLOCKS, first = page * CARD_BLOCKS;
    int pages = (positions + CARD_BLOCKS - 1) / CARD_BLOCKS;

    // The card's glass: as it is if nothing changed, the two blocks whose selection changed, or
    // all of it.
    CardLook look;
    memset(&look, 0, sizeof(look));    // (compared whole, padding too)
    look.page = page, look.positions = positions, look.games = g_gameCount, look.selected = selected;
    look.tabLeft = (int)g_tabs[TAB_LEFT].key, look.tabRight = (int)g_tabs[TAB_RIGHT].key, look.tabPressed = g_tabPressed;
    look.labelLeft = g_tabs[TAB_LEFT].label, look.labelRight = g_tabs[TAB_RIGHT].label;
    CardLook was = s_card;
    was.selected = selected;
    if (!s_cardValid || memcmp(&was, &look, sizeof(look)) != 0)
    {
        Canvas c = BottomCanvas();
        Glass(&c, 8, CARD_TOP, 312, CARD_BOTTOM, 10, INDIGO, 40, 90, true, true);
        memcpy(s_cardColumn, At(&c, 19, SCREEN_HEIGHT - 1), COLUMN);     // (inside the card's edge)
        for (int k = 0; k < CARD_BLOCKS && first + k < positions; k++)
            CardBlock(&c, k, first + k, selected);
        DrawTabs(&c);
    }
    else if (s_card.selected != selected)
    {
        Canvas c = { s_bottom, 0, BOTTOM_WIDTH, 0, SCREEN_HEIGHT };
        CardBlock(&c, s_card.selected - first, s_card.selected, selected);
        CardBlock(&c, selected - first, selected, selected);
    }
    s_card = look;
    s_cardValid = true;
    ShowBottom();

    if (pages > 1)
        snprintf(text, sizeof(text), "Page %d of %d", page + 1, pages);
    else if (Sections())
        snprintf(text, sizeof(text), "Played recently");
    else
        snprintf(text, sizeof(text), g_gameCount == 1 ? "%d game" : "%d games", g_gameCount);
    TextRight(GFX_BOTTOM, 302, CARD_TOP + 4, 1, SOFT, text);
    for (int k = 0; k < CARD_BLOCKS && first + k < positions; k++)
    {
        int x, y, i = first + k;
        BlockAt(k, &x, &y);
        if (IsAll(i))
            AllMark(x, y, BLOCK);
        const Game *g = PositionGame(i);
        if (g == NULL)
            continue;
        DrawGameIcon(GFX_BOTTOM, g, x + 8, y + 6, 44, i == selected ? 0 : 40);
        if (!Ui_IsStore(i))
            Bar(GFX_BOTTOM, x + 8, y + 53, 44, 3, g->unlocked, g->total, LAVENDER);
    }

    // The chosen one's name under the card's blocks.
    const Game *g = PositionGame(selected);
    if (IsAll(selected))
    {
        Draw_Text(GFX_BOTTOM, 18, CARD_NAME_Y, 1, WHITE, "All games", 0);
        snprintf(text, sizeof(text), g_gameCount == 1 ? "%d game" : "%d games", g_gameCount);
        TextRight(GFX_BOTTOM, 302, CARD_NAME_Y, 1, LAVENDER, text);
    }
    else if (g == NULL)
        Draw_Text(GFX_BOTTOM, 18, CARD_NAME_Y, 1, DIM, "Empty block", 0);
    else if (Ui_IsStore(selected))
    {
        Draw_Text(GFX_BOTTOM, 18, CARD_NAME_Y, 1, WHITE, "Store", 0);
        if (g_coins >= 0)
            DrawCoins(GFX_BOTTOM, 302 - DrawCoins(GFX_BOTTOM, 0, 0, GOLD, false), CARD_NAME_Y, GOLD, true);
    }
    else
    {
        snprintf(text, sizeof(text), "%d / %d", g->unlocked, g->total);
        int rw = Draw_TextWidth(text, 1);
        TextRight(GFX_BOTTOM, 302, CARD_NAME_Y, 1, LAVENDER, text);
        char name[80];
        Ui_Ellipsize(name, sizeof(name), g->title, 302 - rw - 12 - 18);
        Draw_Text(GFX_BOTTOM, 18, CARD_NAME_Y, 1, WHITE, name, 0);
    }
    DrawTabsText();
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

// One item: a locked one has a dim "Locked" badge, and what unlocks it above its description.
static void DrawStoreItem(int i, int y)
{
    const StoreItem *item = Store_Item(i);
    bool owned = Store_Owned(i);
    const char *needs = Needs(i);
    char text[96];
    int  right = ROW_X + ROW_W - 8, priceX;

    Draw_TrophyScaled(GFX_BOTTOM, ROW_X + 6, y + 6, 44, Ui_StoreIcon(i));
    if (owned)
    {
        priceX = right - BadgeWidth("Owned");
        Badge(GFX_BOTTOM, priceX, y + 6, "Owned", GOOD);
    }
    else if (needs != NULL)
    {
        priceX = right - BadgeWidth("Locked");
        Badge(GFX_BOTTOM, priceX, y + 6, "Locked", DIM);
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
        priceX = right - Draw_TextWidth(text, 1) - 4 - COIN_SIZE;
        DrawCoin(GFX_BOTTOM, priceX, y + 7);
        Draw_Text(GFX_BOTTOM, priceX + COIN_SIZE + 4, y + 6, 1, affordable ? GOLD : DIM, text, 0);
    }
    Ui_Ellipsize(text, sizeof(text), item->name, priceX - 8 - ROW_TEXT_X);
    Draw_Text(GFX_BOTTOM, ROW_TEXT_X, y + 6, 1, owned ? SOFT : WHITE, text, 0);
    if (needs != NULL)
    {
        Ui_Ellipsize(text, sizeof(text), needs, right - ROW_TEXT_X);
        Draw_Text(GFX_BOTTOM, ROW_TEXT_X, y + 23, 1, GOLD, text, 0);
        Ui_DrawWrapped(GFX_BOTTOM, ROW_TEXT_X, y + 23 + LINE_H, right - ROW_TEXT_X, LINE_H, SOFT, item->description, 1);
    }
    else
        Ui_DrawWrapped(GFX_BOTTOM, ROW_TEXT_X, y + 23, right - ROW_TEXT_X, LINE_H, SOFT, item->description, 2);
}

static void DrawStoreList(int scroll, bool loaded)
{
    char text[96];
    Canvas c = BottomCanvas();
    if (g_count > 0)
        ListRows(&c, g_count, scroll, g_selected);
    else if (loaded)
        Glass(&c, 8, LIST_TOP + 10, BOTTOM_WIDTH - 8, LIST_TOP + 140, 10, INDIGO, 40, 90, true, true);
    DrawTabs(&c);
    ShowBottom();

    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Store", 0);
    if (g_coins >= 0)
        DrawCoins(GFX_BOTTOM, BOTTOM_WIDTH - 12 - DrawCoins(GFX_BOTTOM, 0, 0, GOLD, false), 5, GOLD, true);
    if (g_count == 0)
    {
        if (loaded)
        {
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, LIST_TOP + 22, 2, WHITE, "Nothing for sale yet");
            int y = CentredWrapped(GFX_BOTTOM, 30, LIST_TOP + 60, BOTTOM_WIDTH - 60, 16, SOFT,
                                   "Things to spend your Play Coins on will show up here in an update.");
            snprintf(text, sizeof(text), "Achievements earn %d for every %d points.", REWARD_COINS, REWARD_POINTS);
            CentredWrapped(GFX_BOTTOM, 30, y + 6, BOTTOM_WIDTH - 60, 16, DIM, text);
        }
    }
    else
    {
        Draw_ClipRows(CLIP_TOP, CLIP_BOTTOM);
        int first = scroll / ROW_PITCH, y = LIST_TOP - scroll % ROW_PITCH;
        for (int i = first; i < g_count && y < CLIP_BOTTOM; i++, y += ROW_PITCH)
            DrawStoreItem(i, y);
        Draw_ClipRows(0, SCREEN_HEIGHT);
        DrawScrollbar(scroll, g_count);
        DrawPage(g_selected + 1, g_count);
    }
    DrawTabsText();
}

// The position whose block is at x, y on the card's page with position game chosen, or -1. A
// block's tap area reaches halfway into the gaps around it.
static int BlockUnder(int game, int x, int y)
{
    int first = game / CARD_BLOCKS * CARD_BLOCKS;
    for (int k = 0; k < CARD_BLOCKS; k++)
    {
        int bx, by;
        BlockAt(k, &bx, &by);
        if (x >= bx - 6 && x < bx + BLOCK + 6 && y >= by - 6 && y < by + BLOCK + 6)
            return first + k < Ui_RowPositions() ? first + k : -1;
    }
    return -1;
}

extern const Theme THEME_GAMECUBE;

static void DrawBottom(int game, int scroll, bool details, bool loaded)
{
    if (g_picking && HasPickTaps())
        API_FIELD(Theme_PickTaps)(&THEME_GAMECUBE, BlockUnder);     // a tap on a block chooses it
    if (g_picking)
        DrawCard(game);
    else if (Ui_IsStore(game))
        DrawStoreList(scroll, loaded);
    else if (game >= g_gameCount)
    {
        Canvas c = BottomCanvas();
        (void)c;
        ShowBottom();
    }
    else if (details)
        DrawDetails();
    else
        DrawList(game, scroll, loaded);
}

// ---- The Library (theme API 11): every game as glass blocks on a panel, LIB_COLS across and LIB_ROWS
// shown, under a search field and a sort button; SELECT opens the sort and filter sheet over them.

#define LIB_PANEL_X0    4               // the panel under the blocks: kept wide so the blocks' looks
#define LIB_PANEL_X1    316             // (glow included) stay over its plain middle columns
#define LIB_PANEL_Y0    28
#define LIB_PANEL_Y1    210
#define LIB_BLOCK       46
#define LIB_PITCH       56
#define LIB_X           25              // the first block's top left
#define LIB_Y           40
#define LIB_BOX         (LIB_BLOCK + 2 * BLOCK_PAD)
#define LIB_ICON        34
#define TOOL_Y          6               // the search field and the sort button
#define SEARCH_X0       8
#define SEARCH_X1       206
#define SORT_X0         212
#define SORT_X1         312
#define SHEET_LINE_Y    50              // the sheet's lines: Sort by on the left, Show on the right
#define SHEET_PITCH     30
#define SHEET_LINE_H    25
#define SHEET_COL_W     146
#define SHEET_X(column) ((column) == 0 ? 10 : 164)
_Static_assert(LIB_X - BLOCK_PAD >= LIB_PANEL_X0 + 10 &&
               LIB_X + (LIB_COLS - 1) * LIB_PITCH + LIB_BLOCK + BLOCK_PAD <= LIB_PANEL_X1 - 10,
               "the blocks' looks stay over the panel's plain columns");
_Static_assert(LIB_BOX * COLUMN <= sizeof(s_turnImage), "s_turnImage holds a block's canvas");

// The grid as last composed in s_bottom, so another game highlighted on the same rows only redraws
// two blocks.
typedef struct
{
    int top, count, selected, query, tabLeft, tabRight, tabPressed;
    const char *labelLeft, *labelRight;
} LibraryLook;
static LibraryLook s_lib;
static u8   s_libLook[2][LIB_BOX * LIB_BOX * 4];        // a game's block, and the highlighted one's
static bool s_libLookMade[2];
static u8   s_libColumn[COLUMN];        // a column of the panel's glass, as it is under the blocks

static void LibBlockAt(int k, int *x, int *y)
{
    *x = LIB_X + (k % LIB_COLS) * LIB_PITCH;
    *y = LIB_Y + (k / LIB_COLS) * LIB_PITCH;
}

// Shown block k (0 at the top left), highlighted or not.
static void LibBlock(Canvas *c, int k, bool chosen)
{
    int x, y;
    LibBlockAt(k, &x, &y);
    if (!s_libLookMade[chosen])
    {
        MakeLook(s_libLook[chosen], LIB_BLOCK, chosen ? 3 : 1);
        s_libLookMade[chosen] = true;
    }
    PutLook(c, s_libLook[chosen], LIB_BOX, x - BLOCK_PAD, y - BLOCK_PAD, s_libColumn);
}

// A game's initials (no icon: a game card that isn't in), up to two.
static void Initials(const char *title, char *out)
{
    int n = 0;
    for (const char *c = title; *c != '\0' && n < 2; c++)
    {
        bool start = c == title || c[-1] == ' ' || c[-1] == ':' || c[-1] == '-';
        if (start && ((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || (unsigned char)*c >= 0xC0))
            out[n++] = *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c;
    }
    out[n] = '\0';
}

// A magnifying glass with its top left at x, y.
static void Magnifier(int x, int y, Color color)
{
    Draw_RoundRing(GFX_BOTTOM, x, y, 9, 9, 4, 2, color, 16);
    for (int k = 0; k < 3; k++)
        Draw_Rect(GFX_BOTTOM, x + 7 + k, y + 7 + k, 2, 2, color);
}

// The search field's and the sort button's text (their glass is in s_bottom).
static void ToolText(void)
{
    static const char *const SHORT[SORT_COUNT] = { "Recent", "Name", "Most done", "Least done", "Points" };
    char text[64], label[64];
    const char *query = API_FIELD(g_libraryQuery);
    int count = API_FIELD(g_libraryCount), sort = API_FIELD(g_librarySort), show = API_FIELD(g_libraryShow);
    Magnifier(SEARCH_X0 + 7, TOOL_Y + 4, query[0] != '\0' ? WHITE : SOFT);
    if (query[0] != '\0')
    {
        snprintf(text, sizeof(text), "%d of %d", count, g_gameCount);
        int countX = SEARCH_X1 - 8 - Draw_TextWidth(text, 1);
        Draw_Text(GFX_BOTTOM, countX, TOOL_Y + 3, 1, SOFT, text, 0);
        Ui_Ellipsize(label, sizeof(label), query, countX - 6 - (SEARCH_X0 + 22));
        Draw_Text(GFX_BOTTOM, SEARCH_X0 + 22, TOOL_Y + 3, 1, WHITE, label, 0);
    }
    else
    {
        snprintf(text, sizeof(text), g_gameCount == 1 ? "Search %d game" : "Search %d games", g_gameCount);
        Draw_Text(GFX_BOTTOM, SEARCH_X0 + 22, TOOL_Y + 3, 1, SOFT, text, 0);
        TextCentred(GFX_BOTTOM, SEARCH_X1 - 15, 12, TOOL_Y + 3, 1, WHITE, "Y");
    }
    for (int k = 0; k < 3; k++)
        Draw_RoundRect(GFX_BOTTOM, SORT_X0 + 8, TOOL_Y + 5 + 3 * k, 10 - 3 * k, 2, 1, SOFT);
    if (show != SHOW_ALL)
        snprintf(text, sizeof(text), "%s \xB7 %s", SHORT[sort], API_FIELD(Ui_ShowName)(show));
    else
        snprintf(text, sizeof(text), "%s", SHORT[sort]);
    Ui_Ellipsize(label, sizeof(label), text, SORT_X1 - 8 - (SORT_X0 + 23));
    Draw_Text(GFX_BOTTOM, SORT_X0 + 23, TOOL_Y + 3, 1, WHITE, label, 0);
}

// The sort and filter sheet: Sort by in one column, Show in the other, the chosen line of each
// with a filled circle, the highlighted line glowing like a chosen block.
static void DrawSortSheet(void)
{
    char text[32];
    int cursor = API_FIELD(g_sortCursor), sort = API_FIELD(g_librarySort), show = API_FIELD(g_libraryShow);
    Canvas c = BottomCanvas();
    Glass(&c, LIB_PANEL_X0, LIB_PANEL_Y0, LIB_PANEL_X1, LIB_PANEL_Y1, 10, INDIGO, 40, 90, true, true);
    for (int column = 0; column < 2; column++)
    {
        int x = SHEET_X(column), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
        for (int k = 0; k < lines; k++)
        {
            int  y = SHEET_LINE_Y + k * SHEET_PITCH;
            bool on = (column == 0 ? k : SORT_COUNT + k) == cursor;
            Glass(&c, x, y, x + SHEET_COL_W, y + SHEET_LINE_H, 8, INDIGO, on ? 62 : 30, on ? 110 : 55, false, true);
            if (on)
                Selection(&c, x, y, x + SHEET_COL_W, y + SHEET_LINE_H, 8);
        }
    }
    DrawTabs(&c);
    ShowBottom();

    Draw_Text(GFX_BOTTOM, 12, 8, 1, WHITE, "Sort and filter", 0);
    int count = API_FIELD(g_libraryCount);
    snprintf(text, sizeof(text), count == 1 ? "%d game" : "%d games", count);
    TextRight(GFX_BOTTOM, BOTTOM_WIDTH - 12, 8, 1, SOFT, text);
    for (int column = 0; column < 2; column++)
    {
        int x = SHEET_X(column), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
        Draw_Text(GFX_BOTTOM, x + 4, LIB_PANEL_Y0 + 5, 1, SOFT, column == 0 ? "Sort by" : "Show", 0);
        for (int k = 0; k < lines; k++)
        {
            int  y = SHEET_LINE_Y + k * SHEET_PITCH;
            bool chosen = column == 0 ? k == sort : k == show, on = (column == 0 ? k : SORT_COUNT + k) == cursor;
            Draw_RoundRing(GFX_BOTTOM, x + 8, y + 6, 13, 13, 6, 2, chosen ? GOLD : DIM, 16);
            if (chosen)
                Draw_RoundRect(GFX_BOTTOM, x + 11, y + 9, 7, 7, 3, GOLD);
            Draw_Text(GFX_BOTTOM, x + 28, y + 6, 1, on || chosen ? WHITE : SOFT,
                      column == 0 ? API_FIELD(Ui_SortName)(k) : API_FIELD(Ui_ShowName)(k), 0);
        }
    }
    DrawTabsText();
}

static void DrawLibraryBottom(void)
{
    if (API_FIELD(g_sortOpen))
    {
        DrawSortSheet();
        return;
    }
    int count = API_FIELD(g_libraryCount), selected = API_FIELD(g_librarySelected), first = API_FIELD(g_libraryTop) * LIB_COLS;
    const char *query = API_FIELD(g_libraryQuery);

    // The glass: as it is, the two blocks whose highlight changed, or all of it.
    LibraryLook look;
    memset(&look, 0, sizeof(look));    // (compared whole, padding too)
    look.top = first, look.count = count, look.selected = selected, look.query = query[0] != '\0';
    look.tabLeft = (int)g_tabs[TAB_LEFT].key, look.tabRight = (int)g_tabs[TAB_RIGHT].key, look.tabPressed = g_tabPressed;
    look.labelLeft = g_tabs[TAB_LEFT].label, look.labelRight = g_tabs[TAB_RIGHT].label;
    LibraryLook was = s_lib;
    was.selected = selected;
    if (!s_libValid || memcmp(&was, &look, sizeof(look)) != 0)
    {
        Canvas c = BottomCanvas();
        Glass(&c, SEARCH_X0, TOOL_Y, SEARCH_X1, TOOL_Y + TAB_H, 9, INDIGO, 60, 70, false, false);
        if (query[0] == '\0')           // (the Y button that opens the keyboard)
            Glass(&c, SEARCH_X1 - 15, TOOL_Y + 3, SEARCH_X1 - 3, TOOL_Y + 15, 6, GREY_BUTTON, 256, 120, false, false);
        Glass(&c, SORT_X0, TOOL_Y, SORT_X1, TOOL_Y + TAB_H, 9, INDIGO, 60, 70, false, false);
        Glass(&c, LIB_PANEL_X0, LIB_PANEL_Y0, LIB_PANEL_X1, LIB_PANEL_Y1, 10, INDIGO, 40, 90, true, true);
        memcpy(s_libColumn, At(&c, BOTTOM_WIDTH / 2, SCREEN_HEIGHT - 1), COLUMN);     // (the panel's plain middle)
        for (int k = 0; k < LIB_COLS * LIB_ROWS && first + k < count; k++)
            LibBlock(&c, k, first + k == selected);
        DrawTabs(&c);
    }
    else if (s_lib.selected != selected)
    {
        Canvas c = { s_bottom, 0, BOTTOM_WIDTH, 0, SCREEN_HEIGHT };
        if (s_lib.selected - first >= 0 && s_lib.selected - first < LIB_COLS * LIB_ROWS)
            LibBlock(&c, s_lib.selected - first, false);
        if (selected - first >= 0 && selected - first < LIB_COLS * LIB_ROWS)
            LibBlock(&c, selected - first, true);
    }
    s_lib = look;
    s_libValid = true;
    ShowBottom();

    ToolText();
    if (count == 0)
        TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, (LIB_PANEL_Y0 + LIB_PANEL_Y1) / 2 - 7, 1, SOFT,
                    query[0] != '\0' ? "No games match your search." : "No games to show.");
    for (int k = 0; k < LIB_COLS * LIB_ROWS && first + k < count; k++)
    {
        int x, y, i = first + k;
        const Game *g = &g_games[API_FIELD(g_library)[i]];
        bool complete = g->total > 0 && g->unlocked == g->total;
        LibBlockAt(k, &x, &y);
        int ix = x + (LIB_BLOCK - LIB_ICON) / 2, iy = y + 4;
        if (g->hasIcon)
            Draw_IconScaled(GFX_BOTTOM, ix, iy, LIB_ICON, LIB_ICON / 7, g->icon, i == selected ? 0 : 40, NULL, 0);
        else
        {
            char initials[3];
            Initials(g->title, initials);
            Draw_RoundRect(GFX_BOTTOM, ix, iy, LIB_ICON, LIB_ICON, LIB_ICON / 7, TRACK);
            TextCentred(GFX_BOTTOM, ix, LIB_ICON, iy + LIB_ICON / 2 - 7, 1, i == selected ? WHITE : SOFT, initials);
        }
        Bar(GFX_BOTTOM, ix, y + LIB_BLOCK - 6, LIB_ICON, 3, g->unlocked, g->total, complete ? GOLD : LAVENDER);
        if (complete)
            Draw_RoundRect(GFX_BOTTOM, x + LIB_BLOCK - 8, y + 1, 7, 7, 3, GOLD);
    }
    // A scrollbar when there are more rows than shown.
    int rows = (count + LIB_COLS - 1) / LIB_COLS;
    if (rows > LIB_ROWS)
    {
        const int h = LIB_ROWS * LIB_PITCH - (LIB_PITCH - LIB_BLOCK);
        int thumb = h * LIB_ROWS / rows, at = (h - thumb) * (first / LIB_COLS) / (rows - LIB_ROWS);
        Draw_RoundRect(GFX_BOTTOM, LIB_PANEL_X1 - 7, LIB_Y, 3, h, 1, TRACK);
        Draw_RoundRect(GFX_BOTTOM, LIB_PANEL_X1 - 7, LIB_Y + at, 3, thumb < 8 ? 8 : thumb, 1, LAVENDER);
    }
    if (count > 0)
        DrawPage(selected + 1, count);
    DrawTabsText();
}

// What's at x, y on the Library's bottom screen (theme.h ThemeSections.libraryAt).
static int LibraryAt(int x, int y)
{
    if (API_FIELD(g_sortOpen))
    {
        for (int column = 0; column < 2; column++)
        {
            int left = SHEET_X(column), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
            for (int k = 0; k < lines; k++)
            {
                int top = SHEET_LINE_Y + k * SHEET_PITCH;
                if (x >= left && x < left + SHEET_COL_W && y >= top - 2 && y < top + SHEET_LINE_H + 3)
                    return column == 0 ? k : SORT_COUNT + k;
            }
        }
        return LIBRARY_TAP_NONE;
    }
    if (y >= TOOL_Y - 3 && y < TOOL_Y + TAB_H + 3)
        return x < (SEARCH_X1 + SORT_X0) / 2 ? LIBRARY_TAP_SEARCH : LIBRARY_TAP_SORT;
    int c = (x - (LIB_X - 5)) / LIB_PITCH, r = (y - (LIB_Y - 5)) / LIB_PITCH;
    if (x >= LIB_X - 5 && y >= LIB_Y - 5 && c < LIB_COLS && r < LIB_ROWS)
    {
        int i = (API_FIELD(g_libraryTop) + r) * LIB_COLS + c;
        return i < API_FIELD(g_libraryCount) ? i : LIBRARY_TAP_NONE;
    }
    return LIBRARY_TAP_NONE;
}

// The Library's top screen: the highlighted game (game, an index in g_games; -1: none found) as on
// Home, with when it was last played.
static void DrawLibraryTop(int game, int heroLevel)
{
    (void)heroLevel;
    s_plateShown = true;
    ReadClock();
    Draw_Depth(DEPTH_PAGE);
    DrawStatus();
    DrawVersion();
    PromptText(GFX_TOP, 8, TAB_Y, "X", "Settings", false);
    int key = game >= 0 ? KEY_LIBRARY + game : KEY_EMPTY;
    DrawPlate(key);
    if (game < 0)
    {
        bool searched = API_FIELD(g_libraryQuery)[0] != '\0';
        DrawName(searched ? "Nothing found" : "No games", DIM);
        Draw_Text(GFX_TOP, INFO_X + 6, STATS_Y + 8, 1, SOFT, searched ? "No games match your search." : "No games to show.", 0);
        if (searched)
            Draw_Text(GFX_TOP, INFO_X + 6, STATS_Y + 26, 1, DIM, "B clears it.", 0);
        return;
    }
    const Game *g = &g_games[game];
    DrawArrows(key);
    DrawName(g->title, WHITE);
    StatRows(STATS_Y, "Achievements", g->unlocked, g->total, LAVENDER, "Points", g->earned, g->points, GOLD);
    DrawRecent();
    DrawLastPlayed(game);
}

// The Store's top screen: the item highlighted in its list on the plate, its name, its price
// (or Owned, Locked and what unlocks it, Free) and what it is; the store itself until the list
// is there.
// A theme's picture (theme API 12) at the left of the top screen's glass panel (PREVIEW_PANEL_*),
// with a thin lavender edge: store item i's (store) or the settings' theme list's line i. False if
// the app can't give pictures or there's none.
#define PREVIEW_W           180
#define PREVIEW_H           108
#define PREVIEW_PANEL_X     16
#define PREVIEW_PANEL_Y     30
#define PREVIEW_PANEL_W     (TOP_WIDTH - 32)
#define PREVIEW_TEXT_X      (PREVIEW_PANEL_X + 14 + PREVIEW_W + 16)
#define PREVIEW_TEXT_W      (PREVIEW_PANEL_X + PREVIEW_PANEL_W - 14 - PREVIEW_TEXT_X)
static bool DrawPreviewIn(bool store, int i, int h)
{
    if (!HasPreviews())
        return false;
    int px = PREVIEW_PANEL_X + 14, py = PREVIEW_PANEL_Y + (h - PREVIEW_H) / 2;
    Draw_Depth(DEPTH_ICON);
    bool shown = store ? API_FIELD(Ui_DrawStorePreview)(GFX_TOP, i, px, py, PREVIEW_W, PREVIEW_H)
                       : API_FIELD(Ui_DrawThemePreview)(GFX_TOP, i, px, py, PREVIEW_W, PREVIEW_H);
    if (shown)
        Draw_RoundRing(GFX_TOP, px - 2, py - 2, PREVIEW_W + 4, PREVIEW_H + 4, 4, 2, LAVENDER, 12);
    Draw_Depth(DEPTH_PAGE);
    return shown;
}

// A theme for sale, when the app gives pictures: like the settings' top screen, one glass panel
// with its picture (else its icon) at the left and its name, price and what it is beside it (no
// plate: a picture of a screen doesn't fit on it).
static void DrawStoreItemPicture(int i)
{
    char text[96];
    const StoreItem *item = Store_Item(i);
    const char *needs = Needs(i);
    const int h = TAB_Y - 6 - PREVIEW_PANEL_Y, x = PREVIEW_TEXT_X, w = PREVIEW_TEXT_W;
    s_plateShown = false;
    Draw_Depth(0);
    Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    Draw_Depth(DEPTH_PAGE);
    DrawStatus();
    DrawVersion();
    PromptText(GFX_TOP, 8, TAB_Y, "X", "Settings", false);
    ScreenGlass(GFX_TOP, PREVIEW_PANEL_X, PREVIEW_PANEL_Y, PREVIEW_PANEL_W, h, 12, 40);
    if (!DrawPreviewIn(true, i, h))
    {
        Draw_Depth(DEPTH_ICON);
        Draw_IconScaled(GFX_TOP, PREVIEW_PANEL_X + 14 + (PREVIEW_W - PLATE_ICON) / 2, PREVIEW_PANEL_Y + (h - PLATE_ICON) / 2,
                        PLATE_ICON, PLATE_RADIUS, Ui_StoreIcon(i), 0, NULL, 0);
        Draw_Depth(DEPTH_PAGE);
    }
    int y = Ui_DrawWrappedScaled(GFX_TOP, x, PREVIEW_PANEL_Y + 14, w, 2 * LINE_H, 2, WHITE, item->name, 2) + 8;
    if (Store_Owned(i))
        Badge(GFX_TOP, x, y, "Owned", GOOD);
    else if (needs != NULL)
        Badge(GFX_TOP, x, y, "Locked", DIM);
    else if (item->price == 0)
        Draw_Text(GFX_TOP, x, y, 1, GOLD, "Free", 0);
    else
    {
        DrawCoin(GFX_TOP, x, y + 1);
        snprintf(text, sizeof(text), "%d Play Coins", item->price);
        Draw_Text(GFX_TOP, x + COIN_SIZE + 4, y, 1, g_coins >= item->price ? GOLD : DIM, text, 0);
    }
    y += 22;
    if (needs != NULL && !Store_Owned(i))
        y = Ui_DrawWrapped(GFX_TOP, x, y, w, LINE_H + 4, GOLD, needs, 2) + 4;
    Ui_DrawWrapped(GFX_TOP, x, y + 2, w, LINE_H + 3, SOFT, item->description, (PREVIEW_PANEL_Y + h - 10 - y) / (LINE_H + 3));
}

static void DrawStoreTop(int heroLevel)
{
    char text[96];
    (void)heroLevel;
    s_plateShown = true;
    ReadClock();
    Draw_Depth(DEPTH_PAGE);
    DrawStatus();
    DrawVersion();
    PromptText(GFX_TOP, 8, TAB_Y, "X", "Settings", false);
    int key = PlateKey(Ui_StorePosition());
    if (KeyKind(key) == KIND_STORE && HasPreviews() && Store_Item(key - KEY_STORE)->theme != NULL)
    {
        DrawStoreItemPicture(key - KEY_STORE);
        return;
    }
    DrawPlate(key);
    if (KeyKind(key) != KIND_STORE)
    {
        int count = Store_Count();
        DrawName("Store", WHITE);
        DrawCoins(GFX_TOP, INFO_X + 6, STATS_Y + 8, WHITE, true);
        if (count > 0)
            snprintf(text, sizeof(text), "%d of %d items bought", Store_OwnedCount(), count);
        else
            snprintf(text, sizeof(text), "Nothing for sale yet");
        Draw_Text(GFX_TOP, INFO_X + 6, STATS_Y + 30, 1, SOFT, text, 0);
        snprintf(text, sizeof(text), "Achievements earn %d Play Coins for every %d points.", REWARD_COINS, REWARD_POINTS);
        Ui_DrawWrapped(GFX_TOP, INFO_X + 6, RECENT_Y + 8, INFO_RIGHT - 8 - (INFO_X + 6), LINE_H + 4, SOFT, text, 3);
        return;
    }
    int i = key - KEY_STORE;
    const StoreItem *item = Store_Item(i);
    const char *needs = Needs(i);
    const int x = INFO_X + 6, right = INFO_RIGHT - 8;
    DrawName(item->name, WHITE);
    if (Store_Owned(i))
        Badge(GFX_TOP, x, STATS_Y + 8, "Owned", GOOD);
    else if (needs != NULL)
        Badge(GFX_TOP, x, STATS_Y + 8, "Locked", DIM);
    else if (item->price == 0)
        Draw_Text(GFX_TOP, x, STATS_Y + 8, 1, GOLD, "Free", 0);
    else
    {
        DrawCoin(GFX_TOP, x, STATS_Y + 10);
        snprintf(text, sizeof(text), "%d Play Coins", item->price);
        Draw_Text(GFX_TOP, x + COIN_SIZE + 4, STATS_Y + 9, 1, g_coins >= item->price ? GOLD : DIM, text, 0);
    }
    if (needs != NULL && !Store_Owned(i))
    {
        Ui_Ellipsize(text, sizeof(text), needs, right - x);
        Draw_Text(GFX_TOP, x, STATS_Y + 33, 1, GOLD, text, 0);
    }
    else
    {
        Draw_Text(GFX_TOP, x, STATS_Y + 33, 1, SOFT, "You have", 0);
        DrawCoins(GFX_TOP, right - DrawCoins(GFX_TOP, 0, 0, WHITE, false), STATS_Y + 33, WHITE, true);
    }
    Ui_DrawWrapped(GFX_TOP, x, RECENT_Y + 6, right - x, LINE_H + 3, SOFT, item->description, 3);
}

static const ThemeSections SECTIONS_GC =
{
    .libraryColumns = LIB_COLS,
    .libraryRows = LIB_ROWS,
    .drawLibraryTop = DrawLibraryTop,
    .drawStoreTop = DrawStoreTop,
    .drawLibraryBottom = DrawLibraryBottom,
    .libraryAt = LibraryAt,
};

// ---- Popups: a dialog over the dimmed top screen, its title in a coloured band

static void DialogButton(int x, int y, int w, const char *button, const char *label)
{
    Draw_RoundRect(GFX_TOP, x, y, w, 24, 12, Mixed(DIALOG_BOTTOM, INDIGO, 90));
    Draw_RoundRing(GFX_TOP, x, y, w, 24, 12, 1, LAVENDER, 7);
    int lw = Draw_TextWidth(label, 1), gx = x + (w - 14 - 6 - lw) / 2;
    Color b = strcmp(button, "A") == 0 ? GREEN_BUTTON : strcmp(button, "B") == 0 ? RED_BUTTON : GREY_BUTTON;
    Draw_RoundRect(GFX_TOP, gx, y + 5, 14, 14, 7, b);
    TextCentred(GFX_TOP, gx, 14, y + 6, 1, WHITE, button);
    Draw_Text(GFX_TOP, gx + 20, y + 6, 1, WHITE, label, 0);
}

static void DrawPopup(bool alone)
{
    PopupText t;
    char      code[32];

    Ui_PopupText(&t);
    Draw_Depth(0);
    if (alone)
    {
        Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
        Draw_Gradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    }
    else
        Draw_Darken(GFX_TOP, 0, 0, TOP_WIDTH, SCREEN_HEIGHT, 0, 150);

    bool buttons = t.buttonA != NULL || t.buttonB != NULL;
    int  lines = t.lineCount + (t.showCode ? 1 : 0);
    const int w = 360, x = (TOP_WIDTH - w) / 2;
    int  h = 26 + 12 + 16 * lines + (t.progress ? 22 : 0) + (buttons ? 40 : 8) + 4;
    int  y = (SCREEN_HEIGHT - h) / 2;

    Draw_Depth(DEPTH_POPUP);
    Draw_RoundRectGradient(GFX_TOP, x, y, w, h, 12, DIALOG_TOP, DIALOG_BOTTOM);
    Color band = t.problem ? BAD : INDIGO;
    Draw_RoundRect(GFX_TOP, x, y, w, 26, 12, band);
    Draw_Rect(GFX_TOP, x, y + 13, w, 13, band);
    Draw_Rect(GFX_TOP, x + 12, y + 1, w - 24, 1, Mixed(band, WHITE, 90));
    Draw_RoundRing(GFX_TOP, x, y, w, h, 12, 1, LAVENDER, 8);
    TextCentred(GFX_TOP, x, w, y + 7, 1, WHITE, t.title);

    int ly = y + 26 + 10;
    if (t.showCode)
    {
        snprintf(code, sizeof(code), "Error 0x%08lX", (unsigned long)t.code);
        Draw_Text(GFX_TOP, x + 16, ly, 1, SOFT, code, 0);
        ly += 16;
    }
    for (int i = 0; i < t.lineCount; i++, ly += 16)
    {
        if (t.centred)
            TextCentred(GFX_TOP, x, w, ly, 1, i == 0 && t.emphasizeFirst ? WHITE : SOFT, t.lines[i]);
        else
            Draw_Text(GFX_TOP, x + 16, ly, 1, i == 0 ? WHITE : SOFT, t.lines[i], 0);
    }
    if (t.progress)
        Bar(GFX_TOP, x + 24, ly + 6, w - 48, 7, t.done, t.total, LAVENDER);

    const int bw = 130, by = y + h - 34;
    if (t.buttonA != NULL && t.buttonB != NULL)
    {
        DialogButton(TOP_WIDTH / 2 - 8 - bw, by, bw, "B", t.buttonB);
        DialogButton(TOP_WIDTH / 2 + 8, by, bw, "A", t.buttonA);
    }
    else if (t.buttonA != NULL)
        DialogButton((TOP_WIDTH - bw) / 2, by, bw, "A", t.buttonA);
}

// ---- The share screen: the image framed on top, the QR code on a white card below

#define SHARE_SHOWN     184
#define QR_QUIET        4
#define QR_MOST         136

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
    s_plateShown = false;
    static u8 shown[SHARE_SHOWN * SHARE_SHOWN * 3];
    ShareView v;
    Share_View(&v);
    ReadClock();
    Draw_Depth(0);
    Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    DrawStatus();
    const int x = (TOP_WIDTH - SHARE_SHOWN) / 2, y = 20 + (SCREEN_HEIGHT - 20 - SHARE_SHOWN) / 2;
    ScreenGlass(GFX_TOP, x - 7, y - 7, SHARE_SHOWN + 14, SHARE_SHOWN + 14, 12, 70);
    ScaleImage(v.preview, SHARE_PREVIEW, shown, SHARE_SHOWN);
    Draw_Image(GFX_TOP, x, y, SHARE_SHOWN, SHARE_SHOWN, shown);
}

static void DrawShareBottom(void)
{
    ShareView v;
    Share_View(&v);
    Color tone = v.tone == SHARE_GOOD ? GOOD : v.tone == SHARE_BAD ? BAD : SOFT;
    const int width = BOTTOM_WIDTH - 40;

    Canvas c = BottomCanvas();
    DrawTabs(&c);
    ShowBottom();
    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Share", 0);
    switch (v.state)
    {
        case SHARE_OPENING:
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 100, 1, WHITE, "Making the image...");
            return;
        case SHARE_SERVING:
        {
            int total = v.qrSize + 2 * QR_QUIET;
            int module = QR_MOST / total > 4 ? 4 : QR_MOST / total;
            int box = total * module, x = (BOTTOM_WIDTH - box) / 2, y = 22;
            Draw_RoundRect(GFX_BOTTOM, x - 3, y - 3, box + 6, box + 6, 8, LAVENDER);
            Draw_RoundRect(GFX_BOTTOM, x - 1, y - 1, box + 2, box + 2, 6, WHITE);
            for (int my = 0; my < v.qrSize; my++)
                for (int mx = 0; mx < v.qrSize; mx++)
                    if (Share_QrModule(mx, my))
                        Draw_Rect(GFX_BOTTOM, x + (QR_QUIET + mx) * module, y + (QR_QUIET + my) * module, module, module, QR_DARK);
            int ty = y + box + 6;
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, ty, 1, WHITE, "Scan with a phone on the same Wi-Fi");
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, ty + 15, 1, SOFT, v.url);
            if (v.status[0] != '\0')
                TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, ty + 31, 1, tone, v.status);
            break;
        }
        case SHARE_MAKING:
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 90, 1, WHITE, "Getting the image ready...");
            if (v.status[0] != '\0')
                TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 114, 1, tone, v.status);
            break;
        case SHARE_NO_MEMORY:
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 40, 2, WHITE, "Couldn't make the image");
            CentredWrapped(GFX_BOTTOM, 20, 84, width, 16, SOFT, "There wasn't enough memory for it.");
            break;
        default:
        {
            bool failed = v.state == SHARE_SERVER_FAILED;
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 34, 2, WHITE, failed ? "Couldn't start sharing" : "No Wi-Fi connection");
            int y = CentredWrapped(GFX_BOTTOM, 20, 76, width, 16, SOFT, failed ?
                                   "See /achievements/share.log for why." :
                                   "Connect the 3DS to Wi-Fi to send the image to your phone. It's sent from the 3DS "
                                   "itself, so the phone must be on the same network.");
            y = CentredWrapped(GFX_BOTTOM, 20, y + 12, width, 16, WHITE, "Press A to save it to the SD card instead.");
            if (v.status[0] != '\0')
                TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, y + 8, 1, tone, v.status);
            break;
        }
    }
    DrawTabsText();
}

// ---- Settings: the highlighted one explained on top, a row for each below

static void DrawSettingsTop(int item)
{
    s_plateShown = false;
    UiSetting set;
    Ui_Setting(item, &set);
    ReadClock();
    Draw_Depth(0);
    Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    Draw_Depth(DEPTH_PAGE);
    DrawStatus();
    DrawVersion();
    const int x = 16, y = 30, w = TOP_WIDTH - 32, h = 178;
    ScreenGlass(GFX_TOP, x, y, w, h, 12, 40);
    if (g_menu == MENU_THEMES && DrawPreviewIn(false, item, h))
    {
        // A theme: its picture, its name, whether it's in use and what it is beside it.
        int ty = Ui_DrawWrappedScaled(GFX_TOP, PREVIEW_TEXT_X, y + 14, PREVIEW_TEXT_W, 2 * LINE_H, 2, WHITE, set.name, 2) + 8;
        if (set.value[0] != '\0')
        {
            Badge(GFX_TOP, PREVIEW_TEXT_X, ty, set.value, LAVENDER);
            ty += 24;
        }
        Ui_DrawWrapped(GFX_TOP, PREVIEW_TEXT_X, ty + 2, PREVIEW_TEXT_W, LINE_H + 3, SOFT, set.description, (y + h - 10 - ty) / (LINE_H + 3));
        return;
    }
    Draw_Text(GFX_TOP, x + 14, y + 14, 2, WHITE, set.name, 0);
    if (set.value[0] != '\0')
    {
        int bw = BadgeWidth(set.value);
        Badge(GFX_TOP, x + w - 14 - bw, y + 20, set.value, set.on ? LAVENDER : DIM);
    }
    Ui_DrawWrapped(GFX_TOP, x + 14, y + 56, w - 28, LINE_H + 5, SOFT, set.description, 6);
}

static void DrawSettingsBottom(int item)
{
    const int count = Ui_MenuCount();
    // Scrolled in pixels where the app says so (theme API 14: a drag moves the rows with the
    // stylus), else by whole lines.
    const int scroll = HasScrollPixels() ? API_FIELD(g_menuScrollPixels) : g_menuScroll * ROW_PITCH;
    Canvas c = BottomCanvas();
    c.y0 = CLIP_TOP, c.y1 = CLIP_BOTTOM;
    for (int i = scroll / ROW_PITCH; i < count; i++)
    {
        int y = LIST_TOP + i * ROW_PITCH - scroll;
        if (y >= CLIP_BOTTOM)
            break;
        Glass(&c, ROW_X, y, ROW_X + ROW_W, y + ROW_H, 9, INDIGO, i == item ? 62 : 32, i == item ? 110 : 60, true, true);
        if (i == item)
            Selection(&c, ROW_X, y, ROW_X + ROW_W, y + ROW_H, 9);
    }
    c.y0 = 0, c.y1 = SCREEN_HEIGHT;
    DrawTabs(&c);
    ShowBottom();

    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, Ui_MenuTitle(), 0);
    Draw_ClipRows(CLIP_TOP, CLIP_BOTTOM);
    for (int i = scroll / ROW_PITCH; i < count; i++)
    {
        UiSetting set;
        int y = LIST_TOP + i * ROW_PITCH - scroll, right = ROW_X + ROW_W - 10;
        if (y >= CLIP_BOTTOM)
            break;
        Ui_Setting(i, &set);
        if (set.value[0] != '\0')
        {
            int bw = BadgeWidth(set.value);
            Badge(GFX_BOTTOM, right - bw, y + 7, set.value, set.on ? LAVENDER : DIM);
            right -= bw + 6;
        }
        char name[64];
        Ui_Ellipsize(name, sizeof(name), set.name, right - (ROW_X + 12));
        Draw_Text(GFX_BOTTOM, ROW_X + 12, y + 8, 1, WHITE, name, 0);
        Ui_DrawWrapped(GFX_BOTTOM, ROW_X + 12, y + 25, ROW_W - 24, LINE_H, SOFT, set.description, 2);
    }
    Draw_ClipRows(0, SCREEN_HEIGHT);
    if (count > LIST_ROWS)
        DrawPage(item + 1, count);
    DrawTabsText();
}

// ---- The rest

static void DrawLoading(void)
{
    Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    Draw_Gradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    TextCentred(GFX_TOP, 0, TOP_WIDTH, (SCREEN_HEIGHT - LINE_H) / 2, 1, SOFT, "Loading...");
}

// ---- In games (the tracker's banner and list, theme API 8: theme.h ThemeOverlay), laid out as the
// bottom screen here

#define DETAIL_X        8                               // an achievement in full: its glass panel
#define DETAIL_Y        LIST_TOP
#define DETAIL_W        (BOTTOM_WIDTH - 16)
#define DETAIL_H        (CLIP_BOTTOM - LIST_TOP - 2)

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

// Each badge's colour (its label and outline: Badge).
static Color BadgeColor(int style)
{
    switch (style)
    {
        case OV_BADGE_POINTS:           return GOLD;
        case OV_BADGE_PROGRESS:         return LAVENDER;
        case OV_BADGE_MISSABLE:         return MISSABLE;
        case OV_BADGE_UNLOCKED:         return GOOD;
        default:                        return DIM;
    }
}

static void OverlayLayoutGc(OverlayLayout *l)
{
    l->lineH[OV_FONT_SMALL] = LINE_H;
    l->lineH[OV_FONT_LARGE] = 2 * LINE_H;

    OvList *li = &l->list;
    li->top = LIST_TOP, li->pitch = ROW_PITCH, li->height = ROW_H, li->view = LIST_ROWS * ROW_PITCH;
    li->clipTop = CLIP_TOP, li->clipBottom = CLIP_BOTTOM;
    li->iconX = ROW_X + 6, li->iconY = 6, li->iconSize = 44;
    li->nameX = ROW_TEXT_X, li->nameY = 6, li->nameGap = 6;
    li->badgeRight = ROW_X + ROW_W - 8, li->badgeY = 6, li->badgeGap = 4;
    li->descX = ROW_TEXT_X, li->descY = 23, li->descWidth = ROW_X + ROW_W - 8 - ROW_TEXT_X, li->descLineH = LINE_H, li->descLines = 2;
    li->emptyX = BOTTOM_WIDTH / 2, li->emptyY = 100, li->emptyAlign = OV_CENTRE;
    li->nameOn = Ov(WHITE), li->nameOff = Ov(SOFT), li->descOn = Ov(SOFT), li->descOff = Ov(DIM), li->empty = Ov(SOFT);
    snprintf(li->pointsFormat, sizeof(li->pointsFormat), "%%1 pts");
    OvSetText(&li->texts[0], "%1 / %2 unlocked", OV_SHOW_UNLOCKED, OV_LEFT, 12, 5, WHITE);
    OvSetText(&li->texts[1], "%1 / %2 pts", OV_SHOW_POINTS, OV_RIGHT, BOTTOM_WIDTH - 12, 5, GOLD);
    OvSetText(&li->texts[2], "%1 / %2", OV_SHOW_POSITION, OV_CENTRE, BOTTOM_WIDTH / 2, TAB_Y + 3, DIM);
    li->scroll = (OvScroll){ .x = BOTTOM_WIDTH - 8, .y = LIST_TOP, .w = 3, .h = LIST_ROWS * ROW_PITCH - (ROW_PITCH - ROW_H),
                             .radius = 1, .minThumb = 8, .always = 0, .track = Ov(TRACK), .thumb = Ov(LAVENDER) };

    OvDetails *d = &l->details;
    const int bx = DETAIL_X + 10 + ICON_SIZE + 12;
    d->iconX = DETAIL_X + 10, d->iconY = DETAIL_Y + 10;
    d->statusX = bx, d->statusY = DETAIL_Y + 14, d->missableRight = 0, d->missableY = DETAIL_Y + 14, d->badgeGap = 4;
    d->pointsX = bx, d->pointsY = DETAIL_Y + 36;
    d->measuredRight = DETAIL_X + DETAIL_W - 10, d->measuredY = DETAIL_Y + 36;
    d->nameX = DETAIL_X + 10, d->nameY = DETAIL_Y + 10 + ICON_SIZE + 10, d->nameWidth = DETAIL_W - 20;
    d->nameLineH = LINE_H + 4, d->nameLines = 3;
    d->descGap = 4, d->descLineH = LINE_H + 3, d->partLines = 3, d->partsGap = 6, d->bottom = DETAIL_Y + DETAIL_H - 8;
    d->nameOn = d->nameOff = Ov(WHITE), d->desc = Ov(SOFT), d->pointsOn = d->pointsOff = Ov(GOLD);
    d->partsHeading = Ov(WHITE), d->partDone = Ov(GOOD), d->partOpen = Ov(DIM), d->measured = Ov(LAVENDER);
    snprintf(d->pointsFormat, sizeof(d->pointsFormat), "%%1 points");
    OvSetText(&d->texts[0], "%1 of %2", OV_SHOW_POSITION, OV_RIGHT, BOTTOM_WIDTH - 12, 5, SOFT);

    l->blocked = (OvBlocked){ .iconY = -1, .titleY = DETAIL_Y + 82, .textY = DETAIL_Y + 106, .width = DETAIL_W - 32,
                              .lineH = LINE_H + 4, .gap = 6, .title = Ov(WHITE), .text = Ov(SOFT) };
    l->banner = (OvBanner){ .titleX = 40, .titleY = 3, .textX = 40, .textY = 15, .right = BOTTOM_WIDTH - 17, .gap = 6,
                            .title = Ov(GOLD), .text = Ov(WHITE), .rightText = Ov(GOLD) };
    for (int s = 0; s < OV_BADGES; s++)
        l->badges[s] = (OvBadge){ .padLeft = 6, .padRight = 6, .textDy = 1, .text = Ov(BadgeColor(s)) };
}

// A canvas of the whole bottom screen in grey `under`, for a piece drawn over what's there.
static Canvas UnderCanvas(int under)
{
    Canvas c = { s_bottom, 0, BOTTOM_WIDTH, 0, SCREEN_HEIGHT };
    memset(s_bottom, under, sizeof(s_bottom));
    s_cardValid = false;
    s_libValid = false;
    return c;
}

static void OverlayDrawGc(int piece, int arg, int x, int y, int w, int under)
{
    Canvas c;
    switch (piece)
    {
        case OVERLAY_PIECE_LIST:
            c = BottomCanvas();
            DrawTabs(&c);
            ShowBottom();
            DrawTabsText();
            break;
        case OVERLAY_PIECE_DETAILS:
        case OVERLAY_PIECE_BLOCKED:
            c = BottomCanvas();
            Glass(&c, DETAIL_X, DETAIL_Y, DETAIL_X + DETAIL_W, DETAIL_Y + DETAIL_H, 10, INDIGO, 40, 90, true, true);
            if (piece == OVERLAY_PIECE_BLOCKED)
            {
                Glow(&c, BOTTOM_WIDTH / 2.0f, DETAIL_Y + 44, 26, LAVENDER, 70);
                Cube(&c, BOTTOM_WIDTH / 2.0f, DETAIL_Y + 44, 16, 3, 256);
            }
            DrawTabs(&c);
            ShowBottom();
            if (piece == OVERLAY_PIECE_DETAILS)
                Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Achievement", 0);
            DrawTabsText();
            break;
        case OVERLAY_PIECE_ROW:
            c = UnderCanvas(under);
            Glass(&c, ROW_X, y, ROW_X + ROW_W, y + ROW_H, 9, INDIGO, arg ? 62 : 32, arg ? 110 : 60, true, true);
            if (arg)
                Selection(&c, ROW_X, y, ROW_X + ROW_W, y + ROW_H, 9);
            ShowBottom();
            break;
        case OVERLAY_PIECE_BADGE:
            Draw_RoundRect(GFX_BOTTOM, x, y, w, 15, 7, Mixed(TRACK, BadgeColor(arg), 50));
            Draw_RoundRing(GFX_BOTTOM, x, y, w, 15, 7, 1, BadgeColor(arg), 12);
            break;
        case OVERLAY_PIECE_BANNER:      // a strip of dark glass with a cube at its left
        {
            const int x0 = 8, x1 = BOTTOM_WIDTH - 8, y0 = 1, y1 = OVERLAY_BANNER_H;
            c = UnderCanvas(under);
            for (int px = x0; px < x1; px++)
                for (int py = y0; py < y1; py++)
                {
                    float cover = Clamp01(0.5f - BoxDistance(px + 0.5f, py + 0.5f, x0, y0, x1, y1, 10));
                    if (cover > 0)
                        Mix(At(&c, px, py), Lerp(BG_TOP, BG_BOTTOM, py - y0, y1 - y0), (int)(232 * cover));
                }
            Glass(&c, x0, y0, x1, y1, 10, INDIGO, 70, 120, true, false);
            Glow(&c, 23, 15.5f, 13, LAVENDER, 60);
            Cube(&c, 23, 15.5f, 8.5f, 3, 256);
            ShowBottom();
            break;
        }
    }
}

static const ThemeOverlay OVERLAY_GC = { OverlayLayoutGc, OverlayDrawGc };

static void Reset(void)
{
    TellApp();
    if (HasOverlay())
        API_FIELD(Theme_SetOverlay)(&THEME_GAMECUBE, &OVERLAY_GC);
    if (HasSections())
        API_FIELD(Theme_SetSections)(&THEME_GAMECUBE, &SECTIONS_GC);
    s_shown = -1;                       // no turn to whatever is chosen first
    s_turnTo = -1;                      // (the games may have changed: their icons are taken again)
    s_turnMs = TURN_MS;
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

#define GC_DESCRIPTION  "In the style of the GameCube's menu: deep indigo, glass and cubes, games on a memory card."

const Theme THEME_GAMECUBE =
{
    .id = "gamecube",
    .name = "GameCube",
    .description = GC_DESCRIPTION,
    .font = DRAW_FONT_INTER,
    .listTop = LIST_TOP,
    .listHeight = LIST_ROWS * ROW_PITCH,
    .boxHeight = ROW_PITCH,
    .tabWidth = TAB_TAP_W,
    .tabTop = TAB_TAP_TOP,
    .minPositions = CARD_BLOCKS,
    .gameList = true,
    .pickColumns = CARD_COLUMNS,
    .fadeTop = BG_TOP_RGB,
    .fadeBottom = BG_BOTTOM_RGB,
    .drawLoading = DrawLoading,
    .reset = Reset,
    .animate = Animate,
    .topCovers = TopCovers,
    .drawTopBackground = DrawTopBackground,
    .drawTop = DrawTop,
    .drawPopup = DrawPopup,
    .drawBottom = DrawBottom,
    .drawIdle = DrawIdle,
    .topChanged = TopChanged,
    .drawShareTop = DrawShareTop,
    .drawShareBottom = DrawShareBottom,
    .drawSettingsTop = DrawSettingsTop,
    .drawSettingsBottom = DrawSettingsBottom,
};

THEME_MODULE_DEFINE(THEME_GAMECUBE, "gamecube", "GameCube", GC_DESCRIPTION)
