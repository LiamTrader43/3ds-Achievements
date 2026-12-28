// The "Star Chart" theme: a night sky, drawn from scratch. Each game is a constellation with a star
// for each of its achievements (a share of them, for a big set), lit as they're unlocked; a stretch
// whose stars are all lit gets its line. On top, the chosen game's figure, its icon in a gold ring
// and its numbers; below, the games as round icons, each with a ring that fills as it's completed.
//
// The sky is drawn once into the theme's own image (the framebuffer's order), and the chosen game's
// figure into a copy of it, which the app shows whole (Draw_Hero). When another game is chosen its
// stars light up one after another, and a few stars of the sky twinkle: in frames where nothing else
// is redrawn only their small boxes are copied to the screen (drawIdle, Draw_Pixels). Text, icons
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

// Built for theme API 8 (app 2.5.0 on): taps on the games, the flags, Draw_Pixels and the look in
// games are all there.
#define THEME_MODULE_API    8
#include "theme_module.h"           // after every other header

extern const Theme THEME_STARCHART;

// Home, the Library and the Store (theme API 11) are read through the api only when
// the app has them, so the theme still loads (and looks as before) in older apps.
#ifdef THEME_MODULE
#define HAS_SECTIONS        (theme_api->version >= 11 && theme_api->size >= THEME_API_SIZE_11)
#define API11(name)         (theme_api->name)
#define API11_DATA(name)    (*theme_api->name)
#define HAS_PREVIEWS        (theme_api->version >= 12 && theme_api->size >= THEME_API_SIZE_12)   // pictures of the themes
#define API12(name)         (theme_api->name)
#define HAS_PLAY_TIME       (theme_api->version >= 13 && theme_api->size >= THEME_API_SIZE_13)   // play time from the 3DS's play log
#define HAS_SCROLL_PIXELS   (theme_api->version >= 14 && theme_api->size >= THEME_API_SIZE_14)   // the settings' scroll in pixels
#define MENU_SCROLL_PIXELS  (*theme_api->g_menuScrollPixels)
#define HAS_PARTS_VIEW      (theme_api->version >= 15 && theme_api->size >= THEME_API_SIZE_15)   // parts scroll in the full view
#define API15(name)         (theme_api->name)
#define API13(name)         (theme_api->name)
#else
#define HAS_SECTIONS        true
#define API11(name)         name
#define API11_DATA(name)    name
#define HAS_PREVIEWS        true
#define API12(name)         name
#define HAS_PLAY_TIME       true
#define HAS_SCROLL_PIXELS   true
#define MENU_SCROLL_PIXELS  g_menuScrollPixels
#define HAS_PARTS_VIEW      true
#define API15(name)         name
#define API13(name)         name
#endif
#ifdef STAR_NO_SECTIONS                 // (a PC test: as in an app without them)
#undef HAS_SECTIONS
#define HAS_SECTIONS        false
#endif

// ---- Colours
static const Color WHITE = { 255, 255, 255 };
static const Color BLACK = { 0, 0, 0 };
static const Color LIT = { 255, 244, 214 };             // a lit star
static const Color LIT_GLOW = { 255, 214, 150 };
static const Color UNLIT = { 136, 150, 206 };           // one still to light
static const Color LINE = { 200, 212, 255 };            // a finished stretch
static const Color SOFT = { 196, 206, 240 };            // text
static const Color DIM = { 120, 132, 182 };             // labels, locked, nothing there
static const Color LABEL = { 128, 142, 198 };           // the chart's own lettering
static const Color GOLD = { 255, 210, 120 };            // progress, points, the selection
static const Color GOLD_SOFT = { 220, 190, 130 };
static const Color TRACK = { 48, 56, 104 };             // an empty bar or ring
static const Color GOOD = { 120, 224, 160 };
static const Color BAD = { 240, 100, 110 };
static const Color MISSABLE = { 255, 150, 110 };
static const Color PANEL = { 12, 15, 40 };              // panels
static const Color ROW = { 22, 28, 66 };                // a list's rows (see-through)
static const Color ROW_SELECTED = { 36, 42, 92 };
static const Color BUTTON_A = { 255, 210, 120 };        // the prompts' buttons
static const Color BUTTON_B = { 226, 110, 132 };
static const Color BUTTON_X = { 78, 90, 150 };
static const Color KEY_DARK = { 34, 26, 10 };           // A's letter
static const Color KEY_NAVY = { 58, 66, 108 };          // the L and R keys by the sections' names
static const Color DIALOG_TOP = { 30, 36, 82 };
static const Color DIALOG_BOTTOM = { 10, 12, 32 };
static const Color BG_TOP = { 10, 13, 32 };             // the bottom screen
static const Color BG_BOTTOM = { 4, 5, 16 };
static const Color COIN_RIM = { 170, 116, 24 };
static const Color COIN_FACE = { 255, 204, 80 };
static const Color STORE_RING = { 132, 112, 70 };
static const Color QR_DARK = { 12, 14, 34 };
static const Color QR_LIGHT = { 236, 238, 248 };
#define BG_TOP_RGB      { 10, 13, 32 }
#define BG_BOTTOM_RGB   { 4, 5, 16 }

// ---- Layout
#define DEPTH_SKY       -6              // 3D: the chart behind the screen,
#define DEPTH_TEXT      0               // the column's text on it,
#define DEPTH_ICON      3               // the chosen game's icon in front,
#define DEPTH_POPUP     8               // popups in front of everything
#define COL_X0          228             // the details' column (clear of the arrow at the right edge)
#define COL_X1          388
#define REGION_X0       (-HERO_MARGIN)  // what's made again for each figure (from s_regionBase), up to the
#define REGION_X1       (COL_X0 - 12)   // column (the figures and the twinkles stay left of it)
#define REGION_Y0       38
#define REGION_Y1       214
#define AREA_X0         24              // where a figure's stars go
#define AREA_Y0         48
#define AREA_X1         (REGION_X1 - 16)
#define AREA_Y1         202
#define LABEL_X         24              // the figure's name, spaced out like a chart's
#define LABEL_Y         22
#define LABEL_RIGHT     (COL_X0 - 8)
#define COL_W           (COL_X1 - COL_X0)
#define COL_CX          ((COL_X0 + COL_X1) / 2)
#define ICON_BIG        56
#define ICON_TOP        30
#define NAME_Y          (ICON_TOP + ICON_BIG + 8)
#define ARROW_Y         120
#define TAB_Y           216
#define TAB_H           18
#define TAB_TAP_W       104
#define TAB_TAP_TOP     210
#define LIST_TOP        24              // the bottom screen's rows (achievements, store, settings)
#define LIST_ROWS       3
#define ROW_X           12
#define ROW_W           296
#define ROW_H           56
#define ROW_PITCH       62
#define ROW_TEXT_X      (ROW_X + 58)
#define CLIP_TOP        (LIST_TOP - 2)
#define CLIP_BOTTOM     (LIST_TOP + LIST_ROWS * ROW_PITCH)
#define PAD             6               // how far a row's glow reaches past it
#define GRID_COLUMNS    4               // the games while choosing: 4 across, 2 down a page
#define GRID_PAGE       8
#define GRID_X0         46
#define GRID_DX         76
#define GRID_Y0         72
#define GRID_DY         78
#define DISC            42              // a game's round icon there
#define DISC_RING       27              // and its progress ring's radius
#define COIN_SIZE       11
#define DETAIL_X        8               // an achievement in full: its panel
#define DETAIL_Y        LIST_TOP
#define DETAIL_W        (BOTTOM_WIDTH - 16)
#define DETAIL_H        (CLIP_BOTTOM - LIST_TOP - 2)

#define COLUMN          (SCREEN_HEIGHT * 3)

// ---- Maths (the C library's isn't there for add-ons)

static float Abs(float v)           { return v < 0 ? -v : v; }
static float Max(float a, float b)  { return a > b ? a : b; }
static float Min(float a, float b)  { return a < b ? a : b; }
static float Clamp01(float v)       { return v < 0 ? 0 : v > 1 ? 1 : v; }
static int   Floor(float v)         { int i = (int)v; return (float)i > v ? i - 1 : i; }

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

#define PI      3.14159265f
#define TAU     6.28318531f

static float Sin(float x)
{
    x -= TAU * (float)(int)(x / TAU);
    if (x > PI)
        x -= TAU;
    else if (x < -PI)
        x += TAU;
    if (x > PI / 2)
        x = PI - x;
    else if (x < -PI / 2)
        x = -PI - x;
    float x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}
static float Cos(float x)           { return Sin(x + PI / 2); }

// The angle of (x, y) from the x axis (radians, -PI..PI).
static float Atan2(float y, float x)
{
    float ax = Abs(x), ay = Abs(y);
    if (ax < 1e-6f && ay < 1e-6f)
        return 0;
    float a = ax > ay ? ay / ax : ax / ay, s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax)
        r = PI / 2 - r;
    if (x < 0)
        r = PI - r;
    return y < 0 ? -r : r;
}

// e to the -x (x >= 0), near enough for a glow.
static float ExpNeg(float x)
{
    if (x >= 8)
        return 0;
    float t = 1 - x / 8;
    t *= t, t *= t, t *= t;
    return t;
}

static u32 s_seed;
static u32 Random(void)
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return s_seed >> 8;
}
static float RandomFloat(float a, float b)  { return a + (b - a) * (float)(Random() & 0xFFFF) / 65535.0f; }

// Smooth noise 0-1 (for the Milky Way).
static float Hash(int x, int y, u32 seed)
{
    u32 h = (u32)x * 374761393u + (u32)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

static float Noise(float x, float y, u32 seed)
{
    int xi = Floor(x), yi = Floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    float a = Hash(xi, yi, seed), b = Hash(xi + 1, yi, seed), c = Hash(xi, yi + 1, seed), d = Hash(xi + 1, yi + 1, seed);
    float top = a + (b - a) * fx, bottom = c + (d - c) * fx;
    return top + (bottom - top) * fy;
}

static Color Lerp(Color a, Color b, int t, int of)
{
    Color c = { (u8)(a.r + (b.r - a.r) * t / of), (u8)(a.g + (b.g - a.g) * t / of), (u8)(a.b + (b.b - a.b) * t / of) };
    return c;
}

static Color Mixed(Color under, Color over, int a)
{
    Color c = { (u8)(under.r + ((over.r - under.r) * a >> 8)), (u8)(under.g + ((over.g - under.g) * a >> 8)),
                (u8)(under.b + ((over.b - under.b) * a >> 8)) };
    return c;
}

static Color BottomBackground(int y)
{
    return Lerp(BG_TOP, BG_BOTTOM, y, SCREEN_HEIGHT - 1);
}

// ---- Drawing into the theme's own images: columns, each from its bottom row up (the framebuffer's
// order), BGR, or BGRA with the colours already times the alpha (the rows' looks), with smooth edges
// and see-through colours.

typedef struct
{
    u8  *p;
    int  bpp;               // 3: BGR, every pixel set; 4: BGRA, premultiplied
    int  columnBytes;
    int  x0, y0, w, h;      // the image's left column and top row, in the coordinates drawn in
    int  clipY0, clipY1;    // only these rows are drawn
} Surf;

static inline u8 *SurfAt(const Surf *s, int x, int y)
{
    return s->p + (x - s->x0) * s->columnBytes + (s->y0 + s->h - 1 - y) * s->bpp;
}

static inline bool SurfIn(const Surf *s, int x, int y)
{
    return x >= s->x0 && x < s->x0 + s->w && y >= s->y0 && y < s->y0 + s->h && y >= s->clipY0 && y < s->clipY1;
}

// color over pixel p, a of 256.
static inline void Mix(u8 *p, Color color, int a)
{
    if (a >= 256)
    {
        p[0] = color.b, p[1] = color.g, p[2] = color.r;
        return;
    }
    p[0] = (u8)(p[0] + (((int)color.b - p[0]) * a >> 8));
    p[1] = (u8)(p[1] + (((int)color.g - p[1]) * a >> 8));
    p[2] = (u8)(p[2] + (((int)color.r - p[2]) * a >> 8));
}

static void Plot(const Surf *s, int x, int y, Color c, int a)
{
    if (a <= 0 || !SurfIn(s, x, y))
        return;
    a = a > 256 ? 256 : a;
    u8 *p = SurfAt(s, x, y);
    if (s->bpp == 3)
    {
        Mix(p, c, a);
        return;
    }
    p[0] = (u8)((c.b * a + p[0] * (256 - a)) >> 8);
    p[1] = (u8)((c.g * a + p[1] * (256 - a)) >> 8);
    p[2] = (u8)((c.r * a + p[2] * (256 - a)) >> 8);
    p[3] = (u8)((255 * a + p[3] * (256 - a)) >> 8);
}

// How far pixel centre (px, py) is outside a rounded box (negative inside).
static float BoxDistance(float px, float py, float x0, float y0, float x1, float y1, float r)
{
    float hx = (x1 - x0) * 0.5f - r, hy = (y1 - y0) * 0.5f - r;
    float qx = Abs(px - (x0 + x1) * 0.5f) - hx, qy = Abs(py - (y0 + y1) * 0.5f) - hy;
    float ox = Max(qx, 0), oy = Max(qy, 0);
    float outside = ox == 0 ? oy : oy == 0 ? ox : Sqrt(ox * ox + oy * oy);
    return outside + Min(Max(qx, qy), 0) - r;
}

// A rounded box: filled (a of 256), its edge ring (ring pixels wide inside its edge, ringA), a glow
// spreading outside it (glow pixels, glowA at its edge), or a soft shadow under it (shadowY lower,
// blurred over shadowBlur pixels, shadowA at most). uniform: what's under the box is the same in
// each of its middle columns, so one is worked out and copied to the others (BGR images only).
typedef struct
{
    float x0, y0, x1, y1, r;
    Color fill;
    int   fillA;
    Color ring;
    float ringW;
    int   ringA;
    Color glow;
    float glowW;
    int   glowA;
    float shadowY, shadowBlur;
    int   shadowA;
    bool  uniform;
} Box;

static void DrawBox(const Surf *s, const Box *b)
{
    float reach = Max(b->glowA > 0 ? b->glowW : 0, b->shadowA > 0 ? b->shadowY + b->shadowBlur : 0) + 1;
    int xa = Floor(b->x0 - reach), xb = Floor(b->x1 + reach) + 1, ya = Floor(b->y0 - reach), yb = Floor(b->y1 + reach) + 1;
    int middle = Floor(b->x0 + b->r) + 2, last = Floor(b->x1 - b->r) - 2;
    for (int x = xa; x < xb; x++)
    {
        if (b->uniform && s->bpp == 3 && x > middle && x < last && middle >= s->x0 && x >= s->x0 && x < s->x0 + s->w)
        {
            int y0 = ya > s->clipY0 ? ya : s->clipY0, y1 = yb < s->clipY1 ? yb : s->clipY1;
            y0 = y0 > s->y0 ? y0 : s->y0, y1 = y1 < s->y0 + s->h ? y1 : s->y0 + s->h;
            if (y1 > y0)
                memcpy(SurfAt(s, x, y1 - 1), SurfAt(s, middle, y1 - 1), (size_t)(y1 - y0) * 3);
            continue;
        }
        for (int y = ya; y < yb; y++)
        {
            if (!SurfIn(s, x, y))
                continue;
            float px = x + 0.5f, py = y + 0.5f;
            if (b->shadowA > 0)
            {
                float d = BoxDistance(px, py - b->shadowY, b->x0, b->y0, b->x1, b->y1, b->r);
                float k = Clamp01((b->shadowBlur - d) / (2 * b->shadowBlur));
                Plot(s, x, y, BLACK, (int)(b->shadowA * k * k * (3 - 2 * k)));
            }
            float d = BoxDistance(px, py, b->x0, b->y0, b->x1, b->y1, b->r);
            if (b->glowA > 0 && d > 0 && d < b->glowW)
            {
                float k = 1 - d / b->glowW;
                Plot(s, x, y, b->glow, (int)(b->glowA * k * k));
            }
            float cover = Clamp01(0.5f - d);
            if (b->fillA > 0 && cover > 0)
                Plot(s, x, y, b->fill, (int)(b->fillA * cover));
            if (b->ringA > 0)
            {
                float ring = cover - Clamp01(0.5f - (d + b->ringW));
                Plot(s, x, y, b->ring, (int)(b->ringA * ring));
            }
        }
    }
}

static Box BoxAt(float x0, float y0, float x1, float y1, float r)
{
    Box b;
    memset(&b, 0, sizeof(b));
    b.x0 = x0, b.y0 = y0, b.x1 = x1, b.y1 = y1, b.r = r;
    return b;
}

// A rounded box whose edge fades out over soft pixels (the dark patch behind the details).
static void SoftBox(const Surf *s, float x0, float y0, float x1, float y1, float r, float soft, Color color, int peak)
{
    for (int x = Floor(x0 - soft); x <= Floor(x1 + soft); x++)
        for (int y = Floor(y0 - soft); y <= Floor(y1 + soft); y++)
        {
            float d = BoxDistance(x + 0.5f, y + 0.5f, x0, y0, x1, y1, r);
            float k = Clamp01(0.5f - d / soft);
            if (k > 0)
                Plot(s, x, y, color, (int)(peak * k * k * (3 - 2 * k)));
        }
}

// A soft round glow.
static void Glow(const Surf *s, float cx, float cy, float r, Color color, int peak)
{
    for (int x = Floor(cx - r); x <= Floor(cx + r); x++)
        for (int y = Floor(cy - r); y <= Floor(cy + r); y++)
        {
            float dx = (x + 0.5f - cx) / r, dy = (y + 0.5f - cy) / r, d = dx * dx + dy * dy;
            if (d < 1)
            {
                float k = 1 - Sqrt(d);
                Plot(s, x, y, color, (int)(peak * k * k));
            }
        }
}

// A star: a glow glowR wide (glowPeak at its centre, falling off smoothly), then a round core coreR
// wide (coreA), both centred on (cx, cy).
static void StarAt(const Surf *s, float cx, float cy, float coreR, Color core, int coreA, float glowR, Color glow, int glowPeak)
{
    float reach = Max(coreR, glowR) + 1;
    for (int x = Floor(cx - reach); x <= Floor(cx + reach); x++)
        for (int y = Floor(cy - reach); y <= Floor(cy + reach); y++)
        {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d2 = dx * dx + dy * dy;
            if (glowPeak > 0 && d2 < glowR * glowR)
            {
                float k = 1 - d2 / (glowR * glowR);
                Plot(s, x, y, glow, (int)(glowPeak * k * k * k));
            }
            if (coreA > 0 && d2 < (coreR + 1) * (coreR + 1))
            {
                float cover = Clamp01(coreR + 0.5f - Sqrt(d2));
                Plot(s, x, y, core, (int)(coreA * cover));
            }
        }
}

// A ring of radius r, width pixels wide: whole, or only sweep (0-1) of it clockwise from the top, or
// dashed (dashes of dash radians).
static void Ring(const Surf *s, float cx, float cy, float r, float width, Color color, int a, float sweep, float dash)
{
    float reach = r + width / 2 + 1, inner = r - width / 2 - 0.5f, outer = r + width / 2 + 0.5f;
    inner = inner > 0 ? inner * inner : 0, outer *= outer;
    for (int x = Floor(cx - reach); x <= Floor(cx + reach); x++)
        for (int y = Floor(cy - reach); y <= Floor(cy + reach); y++)
        {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d2 = dx * dx + dy * dy;
            if (d2 <= inner || d2 >= outer)
                continue;                   // (nowhere near the ring)
            float cover = Clamp01(width / 2 + 0.5f - Abs(Sqrt(d2) - r));
            if (cover <= 0)
                continue;
            if (sweep < 1 || dash > 0)
            {
                float angle = Atan2(dx, -dy);
                angle = angle < 0 ? angle + TAU : angle;
                if (sweep < 1 && angle > sweep * TAU)
                    continue;
                if (dash > 0 && angle - dash * 2 * Floor(angle / (dash * 2)) > dash)
                    continue;
            }
            Plot(s, x, y, color, (int)(a * cover));
        }
}

// A straight line width pixels wide, its ends cut cut pixels short.
static void LineAt(const Surf *s, float ax, float ay, float bx, float by, float width, float cut, Color color, int a)
{
    float dx = bx - ax, dy = by - ay, length = Sqrt(dx * dx + dy * dy);
    if (length <= 2 * cut)
        return;
    float ux = dx / length, uy = dy / length;
    ax += ux * cut, ay += uy * cut, bx -= ux * cut, by -= uy * cut;
    length -= 2 * cut;
    float reach = width / 2 + 1;
    for (int x = Floor(Min(ax, bx) - reach); x <= Floor(Max(ax, bx) + reach); x++)
        for (int y = Floor(Min(ay, by) - reach); y <= Floor(Max(ay, by) + reach); y++)
        {
            float px = x + 0.5f - ax, py = y + 0.5f - ay;
            float across = px * uy - py * ux;
            if (across >= reach || across <= -reach)
                continue;                   // (nowhere near the line)
            float t = px * ux + py * uy;
            t = t < 0 ? 0 : t > length ? length : t;
            float ex = px - ux * t, ey = py - uy * t;
            float cover = Clamp01(width / 2 + 0.5f - Sqrt(ex * ex + ey * ey));
            Plot(s, x, y, color, (int)(a * cover));
        }
}

// A four-pointed sparkle r pixels from its centre to each point, with a faint glow.
static void Sparkle(const Surf *s, float cx, float cy, float r, Color color, int a)
{
    float xs[8], ys[8];
    for (int k = 0; k < 8; k++)
    {
        float angle = k * TAU / 8 - PI / 2, rr = k % 2 == 0 ? r : r * 0.22f;
        xs[k] = cx + Cos(angle) * rr, ys[k] = cy + Sin(angle) * rr;
    }
    Glow(s, cx, cy, r * 0.9f, color, a / 4);
    for (int x = Floor(cx - r) - 1; x <= Floor(cx + r) + 1; x++)
        for (int y = Floor(cy - r) - 1; y <= Floor(cy + r) + 1; y++)
        {
            int hits = 0;
            for (int k = 0; k < 16; k++)
            {
                float px = x + ((k & 3) + 0.5f) / 4, py = y + ((k >> 2) + 0.5f) / 4;
                bool in = false;
                for (int i = 0, j = 7; i < 8; j = i++)
                    if ((ys[i] > py) != (ys[j] > py) && px < (xs[j] - xs[i]) * (py - ys[i]) / (ys[j] - ys[i]) + xs[i])
                        in = !in;
                hits += in;
            }
            Plot(s, x, y, color, a * hits / 16);
        }
}

// ---- The plain sky: a deep blue fading to black, the Milky Way across it, a few hundred stars and
// the faint lines of a printed chart. Made once, in hero.h's format (so Draw_Hero shows it).

static u8   s_sky[HERO_BYTES] __attribute__((aligned(4)));
static bool s_skyMade;

static Surf SkySurf(u8 *pixels)
{
    Surf s = { pixels, 3, COLUMN, -HERO_MARGIN, 0, HERO_WIDTH, SCREEN_HEIGHT, 0, SCREEN_HEIGHT };
    return s;
}

static Color SkyAt(int y)
{
    static const Color TOP = { 6, 8, 24 }, MIDDLE = { 12, 16, 42 }, LOW = { 5, 6, 18 };
    const int middle = SCREEN_HEIGHT * 55 / 100;
    return y < middle ? Lerp(TOP, MIDDLE, y, middle) : Lerp(MIDDLE, LOW, y - middle, SCREEN_HEIGHT - 1 - middle);
}

// Where text goes over the sky (the status line, the figure's name, the details' column, the
// version in the settings): a star there can join a letter (one under the O of "MARIO" read as
// "MARIQ"), so none is put there; in the column only the faintest stay (its shade dims them).
static bool UnderText(float x, float y, float b)
{
    if (y < 19)
        return true;
    if (x >= LABEL_X - 4 && x < LABEL_RIGHT + 4 && y >= LABEL_Y - 4 && y < LABEL_Y + 17)
        return true;
    if (x >= COL_X0 - 4 && x < COL_X1 + 6 && y >= NAME_Y - 4 && b >= 0.1f)
        return true;
    return x >= 322 && y >= TAB_Y - 3;
}

static void MakeSky(void)
{
    Surf s = SkySurf(s_sky);
    for (int column = 0; column < HERO_WIDTH; column++)
    {
        int x = column - HERO_MARGIN;
        u8 *p = s_sky + column * COLUMN + (SCREEN_HEIGHT - 1) * 3;
        for (int y = 0; y < SCREEN_HEIGHT; y++, p -= 3)
        {
            Color c = SkyAt(y);
            float d = (y - (SCREEN_HEIGHT * 0.95f - x * 0.55f)) / 46, band = ExpNeg(d * d), speck = 0;
            if (band > 0.004f)
            {
                float n = 0.55f * Noise(x / 22.0f, y / 22.0f, 3) + 0.3f * Noise(x / 11.0f, y / 11.0f, 5) +
                          0.15f * Noise(x / 5.5f, y / 5.5f, 7);
                band *= 0.35f + 0.9f * n;
                speck = Noise(x / 3.0f, y / 3.0f, 4) * band;
            }
            else
                band = 0;
            int r = c.r + (int)(band * 34 + speck * 20), g = c.g + (int)(band * 36 + speck * 20), b = c.b + (int)(band * 70 + speck * 30);
            p[0] = (u8)(b > 255 ? 255 : b), p[1] = (u8)(g > 255 ? 255 : g), p[2] = (u8)(r > 255 ? 255 : r);
        }
    }
    // A printed chart's lines: arcs of declination and lines of right ascension round a far-off pole.
    const float px = 210, py = 760;
    const Color grid = { 150, 170, 255 };
    float ms[7], mc[7];
    for (int k = 0; k < 7; k++)
        ms[k] = Sin((-30 + 10 * k) * PI / 180 - PI / 2), mc[k] = Cos((-30 + 10 * k) * PI / 180 - PI / 2);
    for (int column = 0; column < HERO_WIDTH; column++)
        for (int y = 0; y < SCREEN_HEIGHT; y++)
        {
            int x = column - HERO_MARGIN;
            float dx = x + 0.5f - px, dy = y + 0.5f - py, d = Sqrt(dx * dx + dy * dy);
            for (int r = 560; r <= 710; r += 50)
            {
                float cover = Clamp01(1 - Abs(d - r));
                if (cover > 0)
                    Plot(&s, x, y, grid, (int)(24 * cover));
            }
            for (int k = 0; k < 7; k++)
            {
                float off = dx * ms[k] - dy * mc[k];
                float cover = Clamp01(1 - Abs(off));
                if (cover > 0)
                    Plot(&s, x, y, grid, (int)(19 * cover));
            }
        }
    // The stars, mostly faint.
    static const Color TINTS[3] = { { 255, 255, 255 }, { 200, 216, 255 }, { 255, 236, 210 } };
    s_seed = 11;
    for (int i = 0; i < 330; i++)
    {
        float x = RandomFloat(-HERO_MARGIN, TOP_WIDTH + HERO_MARGIN), y = RandomFloat(0, SCREEN_HEIGHT);
        float k = RandomFloat(0, 1), b = k * k * k;
        Color tint = TINTS[Random() % 3];
        if (!UnderText(x, y, b))        // (its numbers drawn all the same: the others stay where they were)
            StarAt(&s, x, y, 0.35f + 0.9f * b, tint, (int)(90 + 165 * b), 3.2f, tint, b > 0.55f ? 60 : 0);
    }
    s_skyMade = true;
}

// ---- The top screen: the sky with the details' column darkened and the Settings prompt (s_top),
// the chosen game's figure drawn into it.

static u8   s_top[HERO_BYTES] __attribute__((aligned(4)));
#define SHADE_SOFT      56              // the column's shade fades out over this many pixels
#define REGION_COLUMN   ((REGION_Y1 - REGION_Y0) * 3)
static u8   s_regionBase[(REGION_X1 - REGION_X0) * REGION_COLUMN] __attribute__((aligned(4)));   // s_top's figure region, no figure
static bool s_topReady;
static bool s_sceneShown;           // the top screen shows the chart (not the settings or share screen)

// A prompt's pill and its round button, drawn into an image (the text goes on after): its width.
static Color ButtonColor(const char *button)
{
    return strcmp(button, "A") == 0 ? BUTTON_A : strcmp(button, "B") == 0 ? BUTTON_B : BUTTON_X;
}

// The button's dot: round for a letter, a pill for a longer name (SELECT).
static int ButtonWidth(const char *button)
{
    return button[0] != '\0' && button[1] != '\0' ? Draw_TextWidth(button, 1) + 8 : 12;
}

static int PromptPill(const Surf *s, int x, int y, const char *button, const char *label, bool right, bool pressed)
{
    int bw = ButtonWidth(button), w = 14 + bw + Draw_TextWidth(label, 1), x0 = right ? x - w : x;
    Box pill = BoxAt((float)x0, (float)y, (float)(x0 + w), (float)(y + TAB_H), 9);
    pill.fill = pressed ? Mixed(PANEL, BUTTON_X, 150) : Mixed(PANEL, BUTTON_X, 50), pill.fillA = 235;
    pill.ring = LABEL, pill.ringW = 1, pill.ringA = 120;
    DrawBox(s, &pill);
    Color b = ButtonColor(button);
    Box dot = BoxAt((float)(x0 + 3), (float)(y + 3), (float)(x0 + 3 + bw), (float)(y + 15), 6);
    dot.fill = b, dot.fillA = 256;
    DrawBox(s, &dot);
    return w;
}

static void PromptText(gfxScreen_t screen, int x, int y, const char *button, const char *label, bool right)
{
    int bw = ButtonWidth(button), w = 14 + bw + Draw_TextWidth(label, 1), x0 = right ? x - w : x;
    Draw_Text(screen, x0 + 3 + bw / 2 - Draw_TextWidth(button, 1) / 2, y + 3, 1, strcmp(button, "A") == 0 ? KEY_DARK : WHITE, button, 0);
    Draw_Text(screen, x0 + 7 + bw, y + 3, 1, SOFT, label, 0);
}

static void MakeTop(void)
{
    if (!s_skyMade)
        MakeSky();
    memcpy(s_top, s_sky, sizeof(s_top));
    Surf s = SkySurf(s_top);
    // The column's shade, fading out over a wide stretch so it has no edge to see.
    SoftBox(&s, COL_X0 + 6, 36, TOP_WIDTH + HERO_MARGIN + 60, SCREEN_HEIGHT + 40, 40, SHADE_SOFT, BG_BOTTOM, 160);
    Glow(&s, COL_CX, ICON_TOP + ICON_BIG / 2.0f, 40, GOLD, 70);
    PromptPill(&s, 6, TAB_Y, "X", "Settings", false, false);
    // What each figure is drawn over (the shade reaches into it).
    for (int x = REGION_X0; x < REGION_X1; x++)
        memcpy(s_regionBase + (x - REGION_X0) * REGION_COLUMN, s_top + (x + HERO_MARGIN) * COLUMN + (SCREEN_HEIGHT - REGION_Y1) * 3,
               REGION_COLUMN);
    s_topReady = true;
}

// ---- Home, the Library and the Store: what a position is in the section shown. Without them (an
// older app), the games' positions and the store's last, as always.

static bool Sections(void)
{
    return HAS_SECTIONS && API11(Ui_Sections)();
}

static int Section(void)
{
    return Sections() ? API11_DATA(g_section) : SECTION_HOME;
}

// The store's position (in the Store; a Library game can have the same number).
static bool IsStorePos(int i)
{
    return Ui_IsStore(i) && (!Sections() || Section() == SECTION_STORE);
}

// Home's last position: every game (it opens the Library).
static bool IsAllPos(int i)
{
    return Sections() && Section() == SECTION_HOME && API11(Ui_IsAll)(i);
}

// The game at position i, the store's tile, or NULL (an empty position, every game).
static const Game *PositionGame(int i)
{
    if (!Sections())
        return i < g_gameCount ? &g_games[i] : Ui_IsStore(i) ? &g_storeTile : NULL;
    switch (Section())
    {
        case SECTION_HOME:      return i >= 0 && i < API11(Ui_HomeGames)() ? &g_games[i] : NULL;
        case SECTION_LIBRARY:   return i >= 0 && i < g_gameCount ? &g_games[i] : NULL;
        default:                return IsStorePos(i) ? &g_storeTile : NULL;
    }
}

// ---- Figures: the chosen position's stars, in the order they light up.

#define STAR_MOST       140             // a bigger set: each star is a share of it
#define NODE_MOST       12
#define EDGE_MOST       (NODE_MOST + 1)
#define NO_EDGE         0xFF

typedef struct
{
    float x, y;
    u8    node;             // one of the figure's main stars
    u8    bright;           // of 255
} Star;

static Star  s_stars[STAR_MOST];
static int   s_starCount, s_litTarget;
static float s_nodeX[NODE_MOST], s_nodeY[NODE_MOST];
static int   s_nodeCount;
static u8    s_edgeA[EDGE_MOST], s_edgeB[EDGE_MOST];
static int   s_edgeDoneAt[EDGE_MOST];   // the star whose lighting finishes the stretch
static int   s_edgeCount;

static bool Crosses(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy)
{
    float d1 = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax), d2 = (bx - ax) * (dy - ay) - (by - ay) * (dx - ax);
    float d3 = (dx - cx) * (ay - cy) - (dy - cy) * (ax - cx), d4 = (dx - cx) * (by - cy) - (dy - cy) * (bx - cx);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}

static void AddStar(float x, float y, bool node, int bright)
{
    if (s_starCount >= STAR_MOST)
        return;
    Star *t = &s_stars[s_starCount++];
    t->x = x, t->y = y, t->node = node, t->bright = (u8)bright;
}

// The stars along a stretch from node a to node b (not the nodes), count of them.
static void AddStretch(int a, int b, int count)
{
    float ax = s_nodeX[a], ay = s_nodeY[a], bx = s_nodeX[b], by = s_nodeY[b];
    float dx = bx - ax, dy = by - ay, length = Sqrt(dx * dx + dy * dy);
    float nx = length > 0 ? -dy / length : 0, ny = length > 0 ? dx / length : 0;
    for (int j = 0; j < count; j++)
    {
        float t = (j + 1.0f) / (count + 1), wobble = RandomFloat(-1.3f, 1.3f);
        AddStar(ax + dx * t + nx * wobble, ay + dy * t + ny * wobble, false, (int)RandomFloat(190, 255));
    }
}

// A game's figure, the same every time for the same game: main stars spread over the area, joined
// like a constellation (the shortest lines joining them all, and one more closing a loop), with the
// rest of its stars along those lines. total: its achievements; unlocked of them lit.
static void MakeGameFigure(u64 titleId, int total, int unlocked)
{
    s_seed = (u32)titleId ^ (u32)(titleId >> 32) ^ 0x9E3779B9u;
    for (int i = 0; i < 4; i++)
        Random();
    int stars = total < STAR_MOST ? total : STAR_MOST;
    if (stars <= 0)
        return;
    int nodes = 8 + (int)(Random() % 4);
    nodes = nodes > stars ? stars : nodes;

    // Main stars: no two too close (the rule loosened if they won't fit).
    float spacing = 36;
    for (int tries = 0; s_nodeCount < nodes && tries < 2000; tries++)
    {
        if (tries % 300 == 299)
            spacing *= 0.85f;
        float x = RandomFloat(AREA_X0, AREA_X1), y = RandomFloat(AREA_Y0, AREA_Y1);
        bool fits = true;
        for (int i = 0; i < s_nodeCount && fits; i++)
        {
            float dx = x - s_nodeX[i], dy = y - s_nodeY[i];
            fits = dx * dx + dy * dy >= spacing * spacing;
        }
        if (fits)
            s_nodeX[s_nodeCount] = x, s_nodeY[s_nodeCount++] = y;
    }
    nodes = s_nodeCount;

    // The shortest lines joining them all (Prim's), from the leftmost.
    int  root = 0, parent[NODE_MOST];
    bool in[NODE_MOST];
    float best[NODE_MOST];
    for (int i = 1; i < nodes; i++)
        if (s_nodeX[i] < s_nodeX[root])
            root = i;
    for (int i = 0; i < nodes; i++)
        in[i] = false, best[i] = 1e9f, parent[i] = -1;
    best[root] = 0;
    int joinOrder[NODE_MOST], joined = 0;
    for (int step = 0; step < nodes; step++)
    {
        int next = -1;
        for (int i = 0; i < nodes; i++)
            if (!in[i] && (next < 0 || best[i] < best[next]))
                next = i;
        in[next] = true;
        joinOrder[joined++] = next;
        for (int i = 0; i < nodes; i++)
            if (!in[i])
            {
                float dx = s_nodeX[i] - s_nodeX[next], dy = s_nodeY[i] - s_nodeY[next], d = dx * dx + dy * dy;
                if (d < best[i])
                    best[i] = d, parent[i] = next;
            }
    }

    // Visited from the root, each line in turn (a child after its parent), so the figure lights up
    // along its lines.
    int order[NODE_MOST], count = 0, stack[NODE_MOST], top = 0;
    stack[top++] = root;
    while (top > 0)
    {
        int n = stack[--top];
        order[count++] = n;
        for (int k = joined - 1; k >= 0; k--)       // (pushed backwards: visited in joining order)
            if (parent[joinOrder[k]] == n)
                stack[top++] = joinOrder[k];
    }
    for (int k = 1; k < count; k++)
        s_edgeA[s_edgeCount] = (u8)parent[order[k]], s_edgeB[s_edgeCount++] = (u8)order[k];

    // One more line closing a loop: the shortest that crosses none and isn't too long.
    int loopA = -1, loopB = -1;
    float loopBest = 78 * 78;
    for (int i = 0; i < nodes; i++)
        for (int j = i + 1; j < nodes; j++)
        {
            if (parent[i] == j || parent[j] == i)
                continue;
            float dx = s_nodeX[i] - s_nodeX[j], dy = s_nodeY[i] - s_nodeY[j], d = dx * dx + dy * dy;
            if (d >= loopBest)
                continue;
            bool clear = true;
            for (int e = 0; e < s_edgeCount && clear; e++)
            {
                int a = s_edgeA[e], b = s_edgeB[e];
                if (a == i || a == j || b == i || b == j)
                    continue;
                clear = !Crosses(s_nodeX[i], s_nodeY[i], s_nodeX[j], s_nodeY[j], s_nodeX[a], s_nodeY[a], s_nodeX[b], s_nodeY[b]);
            }
            if (clear)
                loopBest = d, loopA = i, loopB = j;
        }
    int small = stars - nodes;
    if (loopA >= 0 && small >= nodes)
        s_edgeA[s_edgeCount] = (u8)loopA, s_edgeB[s_edgeCount++] = (u8)loopB;

    // The other stars shared out by length.
    float length[EDGE_MOST], all = 0;
    int   share[EDGE_MOST], given = 0;
    for (int e = 0; e < s_edgeCount; e++)
    {
        float dx = s_nodeX[s_edgeB[e]] - s_nodeX[s_edgeA[e]], dy = s_nodeY[s_edgeB[e]] - s_nodeY[s_edgeA[e]];
        length[e] = Sqrt(dx * dx + dy * dy), all += length[e];
    }
    for (int e = 0; e < s_edgeCount; e++)
        share[e] = all > 0 ? (int)(small * length[e] / all) : 0, given += share[e];
    for (int k = 0; given < small && s_edgeCount > 0; k++, given++)
        share[k % s_edgeCount]++;

    // In lighting order: the root, then each line's stars and the star it reaches.
    AddStar(s_nodeX[root], s_nodeY[root], true, 255);
    for (int e = 0; e < s_edgeCount; e++)
    {
        AddStretch(s_edgeA[e], s_edgeB[e], share[e]);
        bool loop = loopA >= 0 && e == s_edgeCount - 1;
        if (!loop)
            AddStar(s_nodeX[s_edgeB[e]], s_nodeY[s_edgeB[e]], true, 255);
        s_edgeDoneAt[e] = s_starCount - 1;
    }
    s_litTarget = unlocked <= 0 ? 0 : unlocked >= total ? s_starCount : unlocked * s_starCount / total;
    s_litTarget = unlocked > 0 && s_litTarget == 0 ? 1 : s_litTarget;
}

// The store's figure: a coin of stars, all lit.
static void MakeStoreFigure(void)
{
    const float cx = 124, cy = 128;
    s_seed = 99;
    AddStar(cx, cy, true, 255);
    for (int k = 0; k < 30; k++)
    {
        float angle = k * TAU / 30 - PI / 2;
        AddStar(cx + Cos(angle) * 62, cy + Sin(angle) * 62, k % 5 == 0, k % 5 == 0 ? 255 : (int)RandomFloat(200, 255));
    }
    for (int k = 0; k < 18; k++)
    {
        float angle = k * TAU / 18 - PI / 2 + 0.17f;
        AddStar(cx + Cos(angle) * 42, cy + Sin(angle) * 42, false, (int)RandomFloat(170, 230));
    }
    s_litTarget = s_starCount;
}

// Every game (Home's last position): a star for each (a share of them, for many) in a spiral from
// the middle of the chart, as many lit as games are complete.
static int CompleteGames(void)
{
    int complete = 0;
    for (int i = 0; i < g_gameCount; i++)
        complete += g_games[i].total > 0 && g_games[i].unlocked >= g_games[i].total;
    return complete;
}

static void MakeAllFigure(void)
{
    const float cx = (AREA_X0 + AREA_X1) / 2.0f, cy = (AREA_Y0 + AREA_Y1) / 2.0f;
    int stars = g_gameCount < STAR_MOST ? g_gameCount : STAR_MOST, complete = CompleteGames();
    s_seed = 77;
    for (int k = 0; k < stars; k++)
    {
        float r = 8 + 64 * Sqrt((k + 0.5f) / stars), angle = k * 2.39996f;     // (the golden angle)
        AddStar(cx + Cos(angle) * r, cy + Sin(angle) * r * 0.94f, k % 7 == 0, (int)RandomFloat(190, 255));
    }
    s_litTarget = g_gameCount > 0 ? complete * s_starCount / g_gameCount : 0;
    s_litTarget = complete > 0 && s_litTarget == 0 ? 1 : s_litTarget;
}

// ---- Drawing the figure into s_top, and lighting it up

#define LIGHT_DELAY_MS  120             // after another game is chosen, its stars start lighting up
#define TWINKLES        12
#define TWINKLE_BOX     9

typedef struct
{
    float x, y, period, phase;
    Color tint;
} Twinkle;

typedef struct { s16 x, y, w, h; } Rect;
#define RECT_MOST       48

static int     s_figurePos = -2;       // the position whose figure is in s_top (-2: none yet)
static u64     s_figureKey;
static int     s_litDrawn;              // its stars drawn lit so far
static u64     s_lightStart;
static int     s_lightMs;
static Twinkle s_twinkles[TWINKLES];
static int     s_twinkleCount;
static Rect    s_rects[2][RECT_MOST];   // what changed in s_top in this frame and the last
static int     s_rectCount[2];
static bool    s_rectsAll[2];           // too many: the whole figure's region
static int     s_rectFrame;
static u64     s_frameNow;

static void DrawStar(const Surf *s, int i, bool lit)
{
    const Star *t = &s_stars[i];
    int b = t->bright;
    if (t->node)
    {
        if (lit)
            StarAt(s, t->x, t->y, 2.2f, LIT, 256, 8, LIT_GLOW, 120);
        else
            StarAt(s, t->x, t->y, 1.4f, UNLIT, 230, 4.5f, UNLIT, 40);
    }
    else if (lit)
        StarAt(s, t->x, t->y, 1.0f, LIT, 256 * b / 255, 3.6f, LIT_GLOW, 92 * b / 255);
    else
        StarAt(s, t->x, t->y, 0.8f, UNLIT, 225 * b / 255, 0, UNLIT, 0);
}

// A stretch's line: faint while its stars aren't all lit, brighter once they are.
static void DrawEdge(const Surf *s, int e, bool lit)
{
    int a = s_edgeA[e], b = s_edgeB[e];
    LineAt(s, s_nodeX[a], s_nodeY[a], s_nodeX[b], s_nodeY[b], 1.0f, 5, LINE, lit ? 56 : 20);
}

static void AddRect(int x0, int y0, int x1, int y1)
{
    int f = s_rectFrame;
    x0 = x0 < 0 ? 0 : x0, x1 = x1 > REGION_X1 ? REGION_X1 : x1;
    y0 = y0 < REGION_Y0 ? REGION_Y0 : y0, y1 = y1 > REGION_Y1 ? REGION_Y1 : y1;
    if (x1 <= x0 || y1 <= y0 || s_rectsAll[f])
        return;
    if (s_rectCount[f] >= RECT_MOST)
    {
        s_rectsAll[f] = true;
        return;
    }
    s_rects[f][s_rectCount[f]++] = (Rect){ (s16)x0, (s16)y0, (s16)(x1 - x0), (s16)(y1 - y0) };
}

// Lights the stars that should be lit by now (in s_top), noting where.
static void LightUp(void)
{
    if (s_litDrawn >= s_litTarget || s_frameNow < s_lightStart)
        return;
    float t = (float)(s_frameNow - s_lightStart) / (float)s_lightMs;
    t = Clamp01(t);
    t = 1 - (1 - t) * (1 - t);                  // quick at first, settling
    int want = t >= 1 ? s_litTarget : (int)(s_litTarget * t);
    Surf s = SkySurf(s_top);
    for (int i = s_litDrawn; i < want; i++)
    {
        DrawStar(&s, i, true);
        int reach = s_stars[i].node ? 10 : 6;
        AddRect(Floor(s_stars[i].x) - reach, Floor(s_stars[i].y) - reach, Floor(s_stars[i].x) + reach + 1, Floor(s_stars[i].y) + reach + 1);
        for (int e = 0; e < s_edgeCount; e++)
            if (s_edgeDoneAt[e] == i)
            {
                DrawEdge(&s, e, true);
                int a = s_edgeA[e], b = s_edgeB[e];
                AddRect(Floor(Min(s_nodeX[a], s_nodeX[b])) - 2, Floor(Min(s_nodeY[a], s_nodeY[b])) - 2,
                        Floor(Max(s_nodeX[a], s_nodeX[b])) + 3, Floor(Max(s_nodeY[a], s_nodeY[b])) + 3);
            }
    }
    s_litDrawn = want;
}

static float NearestStar(float x, float y)
{
    float best = 1e9f;
    for (int i = 0; i < s_starCount; i++)
    {
        float dx = x - s_stars[i].x, dy = y - s_stars[i].y, d = dx * dx + dy * dy;
        best = d < best ? d : best;
    }
    return best;
}

// A few stars of the sky that twinkle, away from the figure's.
static void PickTwinkles(u32 seed)
{
    static const Color TINTS[3] = { { 255, 255, 255 }, { 200, 216, 255 }, { 255, 236, 210 } };
    s_seed = seed ^ 0x5A5A5A5Au;
    s_twinkleCount = 0;
    for (int tries = 0; s_twinkleCount < TWINKLES && tries < 400; tries++)
    {
        float x = RandomFloat(AREA_X0 + 2, AREA_X1 + 4), y = RandomFloat(AREA_Y0 - 2, AREA_Y1 + 4);
        bool fits = NearestStar(x, y) >= 12 * 12;
        for (int i = 0; i < s_twinkleCount && fits; i++)
        {
            float dx = x - s_twinkles[i].x, dy = y - s_twinkles[i].y;
            fits = dx * dx + dy * dy >= 26 * 26;
        }
        if (!fits)
            continue;
        Twinkle *w = &s_twinkles[s_twinkleCount++];
        w->x = (float)Floor(x) + 0.5f, w->y = (float)Floor(y) + 0.5f;
        w->period = RandomFloat(1.6f, 3.6f), w->phase = RandomFloat(0, TAU);
        w->tint = TINTS[Random() % 3];
    }
}

// The figure for position pos in s_top: the region made plain again, then its stars unlit (they
// light up from LIGHT_DELAY_MS on).
static void ShowFigure(int pos)
{
    const Game *g = PositionGame(pos);
    g = g == &g_storeTile ? NULL : g;
    bool all = IsAllPos(pos);
    u64 key = g != NULL ? g->titleId ^ ((u64)g->unlocked << 40) ^ ((u64)g->total << 52)
            : all ? 3 ^ ((u64)g_gameCount << 8) ^ ((u64)CompleteGames() << 24) : IsStorePos(pos) ? 1 : 2;
    if (pos == s_figurePos && key == s_figureKey)
        return;
    s_figurePos = pos, s_figureKey = key;

    for (int x = REGION_X0; x < REGION_X1; x++)
        memcpy(s_top + (x + HERO_MARGIN) * COLUMN + (SCREEN_HEIGHT - REGION_Y1) * 3, s_regionBase + (x - REGION_X0) * REGION_COLUMN,
               REGION_COLUMN);
    s_starCount = s_nodeCount = s_edgeCount = s_litTarget = 0;
    if (g != NULL)
        MakeGameFigure(g->titleId, g->total, g->unlocked);
    else if (all)
        MakeAllFigure();
    else if (IsStorePos(pos))
        MakeStoreFigure();
    Surf s = SkySurf(s_top);
    for (int e = 0; e < s_edgeCount; e++)
        DrawEdge(&s, e, false);
    for (int i = 0; i < s_starCount; i++)
        DrawStar(&s, i, false);
    s_litDrawn = 0;
    s_lightStart = osGetTime() + LIGHT_DELAY_MS;
    s_lightMs = 250 + 6 * s_litTarget;
    s_lightMs = s_lightMs > 1000 ? 1000 : s_lightMs;
    PickTwinkles(g != NULL ? (u32)g->titleId : (u32)pos);
}

// Copies what changed in s_top (this frame and the last) to the screen.
static void ShowRects(void)
{
    for (int f = 0; f < 2; f++)
    {
        if (s_rectsAll[f])
        {
            Draw_Pixels(GFX_TOP, 0, REGION_Y0, REGION_X1, REGION_Y1 - REGION_Y0,
                        s_top + HERO_MARGIN * COLUMN + (SCREEN_HEIGHT - REGION_Y1) * 3, COLUMN);
            return;
        }
    }
    for (int f = 0; f < 2; f++)
        for (int k = 0; k < s_rectCount[f]; k++)
        {
            const Rect *r = &s_rects[f][k];
            Draw_Pixels(GFX_TOP, r->x, r->y, r->w, r->h, s_top + (r->x + HERO_MARGIN) * COLUMN + (SCREEN_HEIGHT - r->y - r->h) * 3,
                        COLUMN);
        }
}

// The twinkling stars, each in its little box over s_top.
static void ShowTwinkles(void)
{
    u8 box[TWINKLE_BOX * TWINKLE_BOX * 3];
    const int half = TWINKLE_BOX / 2;
    for (int i = 0; i < s_twinkleCount; i++)
    {
        const Twinkle *w = &s_twinkles[i];
        int bx = Floor(w->x) - half, by = Floor(w->y) - half;
        for (int x = 0; x < TWINKLE_BOX; x++)
            memcpy(box + x * TWINKLE_BOX * 3, s_top + (bx + x + HERO_MARGIN) * COLUMN + (SCREEN_HEIGHT - by - TWINKLE_BOX) * 3,
                   TWINKLE_BOX * 3);
        Surf s = { box, 3, TWINKLE_BOX * 3, bx, by, TWINKLE_BOX, TWINKLE_BOX, by, by + TWINKLE_BOX };
        float k = 0.5f + 0.5f * Sin((float)(s_frameNow % 600000u) / 1000.0f * TAU / w->period + w->phase);
        float b = 0.15f + 0.85f * k * k * k;
        StarAt(&s, w->x, w->y, 0.55f + 0.45f * b, w->tint, (int)(256 * b), 3.6f, w->tint, (int)(70 * b));
        Draw_Pixels(GFX_TOP, bx, by, TWINKLE_BOX, TWINKLE_BOX, box, TWINKLE_BOX * 3);
    }
}

// ---- Pieces drawn with the app's own drawing

static void TextRight(gfxScreen_t screen, int right, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, right - Draw_TextWidth(text, scale), y, scale, color, text, 0);
}

static void TextCentred(gfxScreen_t screen, int x, int w, int y, int scale, Color color, const char *text)
{
    Draw_Text(screen, x + (w - Draw_TextWidth(text, scale)) / 2, y, scale, color, text, 0);
}

// Text word-wrapped to width, each line centred, at most maxLines lines (the last cut with "..." if
// it goes on). Returns the y below it.
static int CentredWrapped(gfxScreen_t screen, int x, int y, int width, int lineHeight, int scale, Color color, const char *text,
                          int maxLines)
{
    char line[160];
    for (int n = 0; n < maxLines && *text != '\0'; n++)
    {
        while (*text == ' ')
            text++;
        int length = (int)strlen(text), take = Draw_TextFit(text, scale, width);
        if (length == 0)
            break;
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
        if (n == maxLines - 1 && take < length)
        {
            Ui_EllipsizeScaled(line, sizeof(line), text, width, scale);
            text += length;
        }
        else
        {
            memcpy(line, text, take);
            line[take] = '\0';
            text += take;
        }
        TextCentred(screen, x, width, y, scale, color, line);
        y += lineHeight;
    }
    return y;
}

// Text in capitals with room between the letters, like a chart's lettering, cut at right with "...".
static void Spaced(gfxScreen_t screen, int x, int y, int right, Color color, const char *text, int spacing)
{
    char up[96], c[2] = { 0, 0 };
    int  n = 0, total = 0;
    for (; text[n] != '\0' && n < (int)sizeof(up) - 1; n++)
    {
        unsigned char ch = (unsigned char)text[n];
        up[n] = (char)((ch >= 'a' && ch <= 'z') || (ch >= 0xE0 && ch != 0xF7 && ch != 0xFF) ? ch - 32 : ch);
        c[0] = up[n];
        total += Draw_TextWidth(c, 1) + spacing;
    }
    bool cut = x + total - spacing > right;
    int  dots = 3 * (Draw_TextWidth(".", 1) + spacing);
    for (int i = 0; i < n; i++)
    {
        c[0] = up[i];
        int w = Draw_TextWidth(c, 1);
        if (cut && x + w + spacing + dots > right)
            break;
        x += Draw_Text(screen, x, y, 1, color, c, 0) + spacing;
    }
    for (int k = 0; cut && k < 3; k++)
        x += Draw_Text(screen, x, y, 1, color, ".", 0) + spacing;
}

static void Bar(gfxScreen_t screen, int x, int y, int w, int h, int done, int total, Color color, Color track)
{
    Draw_RoundRect(screen, x, y, w, h, h / 2, track);
    if (total > 0 && done > 0)
    {
        int fill = w * (done > total ? total : done) / total;
        fill = fill < h ? h : fill;
        Draw_RoundRect(screen, x, y, fill, h, h / 2, color);
    }
}

// A small label in a rounded outline (points, Missable); its width.
static int Badge(gfxScreen_t screen, int x, int y, const char *text, Color color)
{
    int w = Draw_TextWidth(text, 1) + 12;
    Draw_RoundRect(screen, x, y, w, 15, 7, Mixed(PANEL, color, 50));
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
            Draw_Text(screen, x, y, 1, DIM, "Couldn't read your Play Coins", 0);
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

// A game's icon in a circle (size across).
static void DrawDisc(gfxScreen_t screen, const Game *g, int x, int y, int size, int dim)
{
    if (g->hasIcon)
        Draw_IconScaled(screen, x, y, size, size / 2, g->icon, dim, NULL, 0);
    else
    {
        Draw_RoundRect(screen, x, y, size, size, size / 2, TRACK);
        TextCentred(screen, x, size, y + size / 2 - 7, 1, SOFT, "?");
    }
}

// A little four-pointed star made of lines (beside text).
static void TextStar(gfxScreen_t screen, int cx, int cy, Color color)
{
    Draw_Rect(screen, cx, cy - 4, 1, 9, Mixed(PANEL, color, 150));
    Draw_Rect(screen, cx - 4, cy, 9, 1, Mixed(PANEL, color, 150));
    Draw_Rect(screen, cx, cy - 2, 1, 5, color);
    Draw_Rect(screen, cx - 2, cy, 5, 1, color);
    Draw_Rect(screen, cx - 1, cy - 1, 3, 3, color);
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

// Home Library Store between the tracker and the date (left and right of the room there): the one
// shown gold and underlined, the L and R keys that switch them at the ends.
static void DrawSections(int left, int right)
{
    const int gap = 12, kgap = 7, kw = 14;
    int textW = 0;
    for (int i = 0; i < SECTION_COUNT; i++)
        textW += Draw_TextWidth(API11(Ui_SectionName)(i), 1);
    int w = 2 * (kw + kgap) + textW + (SECTION_COUNT - 1) * gap, x = (left + right - w) / 2;
    for (int k = 0; k < 2; k++)
    {
        int kx = k == 0 ? x : x + w - kw;
        const char *letter = k == 0 ? "L" : "R";
        Draw_RoundRect(GFX_TOP, kx, 2, kw, 14, 4, KEY_NAVY);
        Draw_Text(GFX_TOP, kx + (kw - Draw_TextWidth(letter, 1) + 1) / 2, 2, 1, SOFT, letter, 0);
    }
    int tx = x + kw + kgap;
    for (int i = 0; i < SECTION_COUNT; i++)
    {
        const char *name = API11(Ui_SectionName)(i);
        int tw = Draw_TextWidth(name, 1);
        bool shown = i == Section();
        Draw_Text(GFX_TOP, tx, 2, 1, shown ? GOLD : DIM, name, 0);
        if (shown)
            Draw_RoundRect(GFX_TOP, tx, 16, tw, 2, 1, GOLD);
        tx += tw + gap;
    }
}

// Along the top: the tracker on the left, the date, time and battery on the right (and the sections
// between them; the date then without its day, for room).
static void DrawStatus(void)
{
    char text[40];
    const char *tracker = g_trackerRunning ? "Tracker on" : "Tracker off";
    Draw_RoundRect(GFX_TOP, 6, 5, 7, 7, 3, g_trackerRunning ? GOOD : DIM);
    Draw_Text(GFX_TOP, 17, 2, 1, SOFT, tracker, 0);

    s_battery = Ui_Battery(&s_charging);
    const int bx = TOP_WIDTH - 28, by = 4;
    Draw_RoundRing(GFX_TOP, bx, by, 20, 9, 2, 1, SOFT, 16);
    Draw_Rect(GFX_TOP, bx + 20, by + 3, 2, 3, SOFT);
    if (s_battery > 0)
        Draw_RoundRect(GFX_TOP, bx + 2, by + 2, 16 * s_battery / 5, 5, 1, s_charging || s_battery > 1 ? GOOD : BAD);
    int hour = s_now.tm_hour % 12 == 0 ? 12 : s_now.tm_hour % 12;
    bool sections = Sections();
    if (sections)
        snprintf(text, sizeof(text), "%s %d   %d:%02d %s", MONTHS[s_now.tm_mon % 12], s_now.tm_mday, hour, s_now.tm_min,
                 s_now.tm_hour < 12 ? "AM" : "PM");
    else
        snprintf(text, sizeof(text), "%s, %s %d   %d:%02d %s", DAYS[s_now.tm_wday % 7], MONTHS[s_now.tm_mon % 12], s_now.tm_mday,
                 hour, s_now.tm_min, s_now.tm_hour < 12 ? "AM" : "PM");
    TextRight(GFX_TOP, bx - 8, 2, 1, SOFT, text);
    if (sections)
        DrawSections(17 + Draw_TextWidth(tracker, 1), bx - 8 - Draw_TextWidth(text, 1));
}

static void DrawVersion(void)
{
    char text[24];
    snprintf(text, sizeof(text), "Ver. %s", Update_AppVersion());
    TextRight(GFX_TOP, TOP_WIDTH - 8, TAB_Y + 3, 1, DIM, text);
}

// ---- The top screen's text, icon and arrows, over the chart

static void DrawArrow(int cx, int cy, int dir)
{
    for (int dy = -7; dy <= 7; dy++)
    {
        int w = 7 - (dy < 0 ? -dy : dy) + 1;
        int x = dir < 0 ? cx - w / 2 - 2 + (7 - w) / 2 : cx - 3;
        Draw_Rect(GFX_TOP, x, cy + dy, w, 1, GOLD);
    }
}

// With a game open: arrows to the games either side (Home's, or the Library's in its order).
static void DrawArrows(int selected)
{
    int index = selected, count = g_gameCount;
    if (Sections())
    {
        if (Section() == SECTION_STORE)
            return;
        if (Section() == SECTION_LIBRARY)
            index = API11_DATA(g_librarySelected), count = API11_DATA(g_libraryCount);
        else
            count = API11(Ui_HomeGames)();
    }
    if (g_picking || index >= count)
        return;
    if (index > 0)
        DrawArrow(8, ARROW_Y, -1);
    if (index < count - 1)
        DrawArrow(TOP_WIDTH - 7, ARROW_Y, 1);
}

// "62 of 105 stars lit" with a star before it, a bar under it, then the points. Returns the y below.
static int DrawStats(int y, const char *first, int done, int total, const char *second)
{
    TextStar(GFX_TOP, COL_X0 + 5, y + 7, LIT);
    Draw_Text(GFX_TOP, COL_X0 + 14, y, 1, SOFT, first, 0);
    Bar(GFX_TOP, COL_X0 + 2, y + 18, COL_W - 4, 4, done, total, GOLD, TRACK);
    Draw_Text(GFX_TOP, COL_X0 + 2, y + 28, 1, SOFT, second, 0);
    return y + 46;
}

static void DrawRecent(int y)
{
    char text[96];
    Spaced(GFX_TOP, COL_X0 + 2, y, COL_X1, DIM, "Recently lit", 2);
    y += 16;
    if (g_recentCount == 0)
    {
        Draw_Text(GFX_TOP, COL_X0 + 2, y, 1, DIM, "None yet", 0);
        return;
    }
    for (int k = 0; k < g_recentCount && k < 2 && y + 16 <= SCREEN_HEIGHT - 4; k++, y += 18)
    {
        int i = g_recent[k];
        Draw_TrophyScaled(GFX_TOP, COL_X0 + 2, y, 15, Ui_AchievementIcon(i, true));
        Ui_Ellipsize(text, sizeof(text), g_names[i], COL_X1 - (COL_X0 + 22));
        Draw_Text(GFX_TOP, COL_X0 + 22, y + 1, 1, WHITE, text, 0);
    }
}

static int s_lastSelected;

static void DrawTopBackground(int heroLevel)
{
    (void)heroLevel;
    if (!s_topReady)
        MakeTop();
    s_frameNow = osGetTime();
    int pos = g_gameCount > 0 ? s_lastSelected : -1;
    if (Section() == SECTION_LIBRARY && API11_DATA(g_libraryCount) == 0)
        pos = -1;                       // (the Library found nothing: no figure)
    if (Section() == SECTION_STORE && !g_picking && g_count > 0 && g_selected < Store_Count() &&
        Store_Item(g_selected)->theme != NULL && HAS_PREVIEWS)
        pos = -1;                       // (a theme's picture goes there: plain sky behind it)
    ShowFigure(pos);
    s_rectFrame ^= 1;
    s_rectCount[s_rectFrame] = 0, s_rectsAll[s_rectFrame] = false;
    LightUp();
    Draw_Hero(s_top, 256, DEPTH_SKY);
}

// What every top screen of the chart has: the twinkling stars, the status line, the Settings prompt.
static void DrawChartPage(void)
{
    s_sceneShown = true;
    ReadClock();
    Draw_Depth(DEPTH_SKY);
    ShowTwinkles();
    DrawStatus();
    PromptText(GFX_TOP, 6, TAB_Y, "X", "Settings", false);
}

// The column's icon: a game's in a circle with a gold ring.
static void DrawColumnIcon(const Game *g)
{
    Draw_Depth(DEPTH_ICON);
    DrawDisc(GFX_TOP, g, COL_CX - ICON_BIG / 2, ICON_TOP, ICON_BIG, 0);
    Draw_RoundRing(GFX_TOP, COL_CX - ICON_BIG / 2 - 3, ICON_TOP - 3, ICON_BIG + 6, ICON_BIG + 6, ICON_BIG / 2 + 3, 2, GOLD, 14);
    Draw_Depth(DEPTH_TEXT);
}

// A game in the column (under its icon): its name, stars and points, when it was last played
// (index: the game's in g_games, or -1 not to say), its latest unlocks.
static void DrawGameColumn(const Game *g, int index)
{
    char text[96];
    int y = CentredWrapped(GFX_TOP, COL_X0, NAME_Y, COL_W, 24, 2, WHITE, g->title, 2) + 6;
    char second[40];
    snprintf(text, sizeof(text), "%d of %d stars lit", g->unlocked, g->total);
    snprintf(second, sizeof(second), "%d / %d points", g->earned, g->points);
    y = DrawStats(y, text, g->unlocked, g->total, second);
    if (index >= 0)
    {
        char when[32];
        API11(Ui_LastPlayed)(index, when, sizeof(when));
        snprintf(text, sizeof(text), "Last played: %s", when);
        Draw_Text(GFX_TOP, COL_X0 + 2, y, 1, DIM, text, 0);
        y += 18;
        char played[32] = "";
        if (HAS_PLAY_TIME)
            API13(Ui_PlayTime)(index, played, sizeof(played));
        if (played[0] != '\0')
        {
            snprintf(text, sizeof(text), "Play time: %s", played);
            Draw_Text(GFX_TOP, COL_X0 + 2, y, 1, DIM, text, 0);
            y += 18;
        }
    }
    if (y + 2 + 16 + 16 <= SCREEN_HEIGHT - 4)      // the heading and at least one line under it
        DrawRecent(y + 2);
}

// The store in the column: its Play Coins, what's been bought, how coins are earned.
static void DrawStoreColumn(void)
{
    char text[96];
    int count = Store_Count();
    int y = CentredWrapped(GFX_TOP, COL_X0, NAME_Y, COL_W, 24, 2, WHITE, "Store", 1) + 6;
    DrawCoins(GFX_TOP, COL_X0 + 2, y, GOLD, true);
    if (count > 0)
        snprintf(text, sizeof(text), "%d of %d items bought", Store_OwnedCount(), count);
    else
        snprintf(text, sizeof(text), "Nothing for sale yet");
    Draw_Text(GFX_TOP, COL_X0 + 2, y + 20, 1, SOFT, text, 0);
    snprintf(text, sizeof(text), "Achievements earn %d Play Coins for every %d points.", REWARD_COINS, REWARD_POINTS);
    Ui_DrawWrapped(GFX_TOP, COL_X0 + 2, y + 44, COL_W - 4, LINE_H + 4, DIM, text, 4);
}

// Every game (Home's last position) in the column: a ring with a little cluster of stars, every
// game's numbers, and where the rest of the games are.
static void DrawAllColumn(void)
{
    char text[96], second[40];
    UiTotals t;
    Ui_Totals(&t);
    int notStarted = 0;
    for (int i = 0; i < g_gameCount; i++)
        notStarted += g_games[i].unlocked == 0;

    Draw_Depth(DEPTH_ICON);
    Draw_RoundRect(GFX_TOP, COL_CX - ICON_BIG / 2, ICON_TOP, ICON_BIG, ICON_BIG, ICON_BIG / 2, PANEL);
    Draw_RoundRing(GFX_TOP, COL_CX - ICON_BIG / 2 - 3, ICON_TOP - 3, ICON_BIG + 6, ICON_BIG + 6, ICON_BIG / 2 + 3, 2, GOLD, 14);
    static const s8 CLUSTER[7][2] = { { 0, 0 }, { -13, -6 }, { 12, -9 }, { -6, 12 }, { 11, 9 }, { -1, -16 }, { -16, 6 } };
    for (int k = 0; k < 7; k++)
        TextStar(GFX_TOP, COL_CX + CLUSTER[k][0], ICON_TOP + ICON_BIG / 2 + CLUSTER[k][1], k == 0 ? LIT : k % 2 ? SOFT : UNLIT);
    Draw_Depth(DEPTH_TEXT);

    int y = CentredWrapped(GFX_TOP, COL_X0, NAME_Y, COL_W, 24, 2, WHITE, "All games", 1) + 6;
    snprintf(text, sizeof(text), "%d of %d stars lit", t.unlocked, t.total);
    snprintf(second, sizeof(second), "%d / %d points", t.earned, t.points);
    y = DrawStats(y, text, t.unlocked, t.total, second);
    snprintf(text, sizeof(text), "%d of %d complete", t.complete, g_gameCount);
    Draw_Text(GFX_TOP, COL_X0 + 2, y, 1, SOFT, text, 0);
    snprintf(text, sizeof(text), "%d not started", notStarted);
    Draw_Text(GFX_TOP, COL_X0 + 2, y + 16, 1, SOFT, text, 0);
    if (y + 36 + 2 * (LINE_H + 3) > SCREEN_HEIGHT)
        return;
    if (g_gameCount > HOME_GAMES)
    {
        snprintf(text, sizeof(text), "Home: the %d played last.", HOME_GAMES);
        Draw_Text(GFX_TOP, COL_X0 + 2, y + 36, 1, DIM, text, 0);
        snprintf(text, sizeof(text), "Library: all %d of them.", g_gameCount);
    }
    else
        snprintf(text, sizeof(text), "Library: search and sort them.");
    Draw_Text(GFX_TOP, COL_X0 + 2, y + 36 + (g_gameCount > HOME_GAMES ? LINE_H + 3 : 0), 1, DIM, text, 0);
}

static void DrawTop(int selected, int heroLevel)
{
    char text[96];
    (void)heroLevel;
    DrawChartPage();

    if (g_gameCount == 0)
    {
        Draw_Depth(DEPTH_TEXT);
        int y = CentredWrapped(GFX_TOP, COL_X0, NAME_Y - 40, COL_W, 24, 2, WHITE, "No games yet", 2);
        CentredWrapped(GFX_TOP, COL_X0, y + 8, COL_W, LINE_H + 4, 1, SOFT, "No games with achievements were found on the SD card.", 6);
        return;
    }
    const Game *g = PositionGame(selected);
    bool all = IsAllPos(selected), store = IsStorePos(selected);
    Spaced(GFX_TOP, LABEL_X, LABEL_Y, LABEL_RIGHT, LABEL, g == NULL ? (all ? "All games" : "Uncharted") : store ? "The store" : g->title, 2);

    Draw_Depth(DEPTH_TEXT);
    DrawArrows(selected);
    if (all)
    {
        DrawAllColumn();
        return;
    }
    if (g == NULL && Sections())
    {
        // An empty spot on Home's chart.
        Draw_Depth(DEPTH_ICON);
        Draw_RoundRing(GFX_TOP, COL_CX - 28, ICON_TOP, ICON_BIG, ICON_BIG, ICON_BIG / 2, 2, DIM, 8);
        return;
    }
    if (g == NULL)
    {
        // An empty position: every game's totals.
        UiTotals t;
        Ui_Totals(&t);
        Draw_Depth(DEPTH_ICON);
        Draw_RoundRing(GFX_TOP, COL_CX - 28, ICON_TOP, ICON_BIG, ICON_BIG, ICON_BIG / 2, 2, DIM, 8);
        Draw_Depth(DEPTH_TEXT);
        int y = CentredWrapped(GFX_TOP, COL_X0, NAME_Y, COL_W, 24, 2, WHITE, "All games", 2) + 6;
        snprintf(text, sizeof(text), "%d of %d stars lit", t.unlocked, t.total);
        char second[40];
        snprintf(second, sizeof(second), "%d / %d points", t.earned, t.points);
        y = DrawStats(y, text, t.unlocked, t.total, second);
        snprintf(text, sizeof(text), "%d of %d complete", t.complete, g_gameCount);
        Draw_Text(GFX_TOP, COL_X0 + 2, y, 1, DIM, text, 0);
        return;
    }
    DrawColumnIcon(g);
    if (store)
        DrawStoreColumn();
    else
        DrawGameColumn(g, Sections() ? selected : -1);
}

// The Library's top screen: the highlighted game as Home shows it (or that nothing was found).
static void DrawLibraryTop(int game, int heroLevel)
{
    (void)heroLevel;
    DrawChartPage();
    if (game < 0 || game >= g_gameCount)
    {
        Spaced(GFX_TOP, LABEL_X, LABEL_Y, LABEL_RIGHT, LABEL, "Uncharted", 2);
        Draw_Depth(DEPTH_TEXT);
        CentredWrapped(GFX_TOP, COL_X0, NAME_Y - 14, COL_W, LINE_H + 4, 1, SOFT,
                       API11_DATA(g_libraryQuery)[0] != '\0' ? "No games match your search." : "No games to show.", 3);
        return;
    }
    const Game *g = &g_games[game];
    Spaced(GFX_TOP, LABEL_X, LABEL_Y, LABEL_RIGHT, LABEL, g->title, 2);
    Draw_Depth(DEPTH_TEXT);
    DrawArrows(game);
    DrawColumnIcon(g);
    DrawGameColumn(g, game);
}

static const char *Needs(int i);

// The Store's top screen: the item highlighted in its list (its icon, name, price, what it is), or
// the store itself until its items are shown; the store's coin of stars beside it.
static int s_storeTopShows = -1;        // the store item DrawStoreTop showed (-1: none)

// A theme's picture (theme API 12) in a gold frame at (x, y): store item i's (store) or the
// settings' theme list's line i. False if the app can't give pictures or there's none.
#define PREVIEW_W       180
#define PREVIEW_H       108
static bool DrawPreviewAt(bool store, int i, int x, int y)
{
    if (!HAS_PREVIEWS)
        return false;
    Draw_Depth(DEPTH_ICON);
    bool shown = store ? API12(Ui_DrawStorePreview)(GFX_TOP, i, x, y, PREVIEW_W, PREVIEW_H)
                       : API12(Ui_DrawThemePreview)(GFX_TOP, i, x, y, PREVIEW_W, PREVIEW_H);
    if (shown)
        Draw_RoundRing(GFX_TOP, x - 3, y - 3, PREVIEW_W + 6, PREVIEW_H + 6, 5, 2, GOLD, 14);
    Draw_Depth(DEPTH_TEXT);
    return shown;
}

static void DrawStoreTop(int heroLevel)
{
    char text[96];
    (void)heroLevel;
    DrawChartPage();
    s_storeTopShows = g_count > 0 ? g_selected : -1;
    Spaced(GFX_TOP, LABEL_X, LABEL_Y, LABEL_RIGHT, LABEL, "The store", 2);
    const StoreItem *item = g_count > 0 ? Store_Item(g_selected) : NULL;
    if (item == NULL)
    {
        DrawColumnIcon(&g_storeTile);
        DrawStoreColumn();
        return;
    }
    // A theme's picture over the chart's left (no twinkles there while it shows: they'd draw over it).
    if (item->theme != NULL &&
        DrawPreviewAt(true, g_selected, (REGION_X1 - PREVIEW_W) / 2, (REGION_Y0 + REGION_Y1 - PREVIEW_H) / 2))
        s_sceneShown = false;
    Draw_Depth(DEPTH_ICON);
    Draw_IconScaled(GFX_TOP, COL_CX - ICON_BIG / 2, ICON_TOP, ICON_BIG, ICON_BIG / 2, Ui_StoreIcon(g_selected), 0, NULL, 0);
    Draw_RoundRing(GFX_TOP, COL_CX - ICON_BIG / 2 - 3, ICON_TOP - 3, ICON_BIG + 6, ICON_BIG + 6, ICON_BIG / 2 + 3, 2, GOLD, 14);
    Draw_Depth(DEPTH_TEXT);
    int y = CentredWrapped(GFX_TOP, COL_X0, NAME_Y, COL_W, 24, 2, WHITE, item->name, 2) + 6;
    const char *needs = Needs(g_selected);
    if (Store_Owned(g_selected))
        Badge(GFX_TOP, COL_X0 + 2, y, "Owned", GOOD);
    else if (needs != NULL)
    {
        Badge(GFX_TOP, COL_X0 + 2, y, "Locked", DIM);
        y = Ui_DrawWrapped(GFX_TOP, COL_X0 + 2, y + 20, COL_W - 4, LINE_H + 3, GOLD, needs, 2) - 20;
    }
    else if (item->price == 0)
        Draw_Text(GFX_TOP, COL_X0 + 2, y, 1, GOLD, "Free", 0);
    else
    {
        bool affordable = g_coins >= item->price;
        snprintf(text, sizeof(text), "%d Play Coins", item->price);
        DrawCoin(GFX_TOP, COL_X0 + 2, y + 1);
        Draw_Text(GFX_TOP, COL_X0 + 2 + COIN_SIZE + 4, y, 1, affordable ? GOLD : DIM, text, 0);
    }
    y += 22;
    int lines = (SCREEN_HEIGHT - 4 - y) / (LINE_H + 3);
    if (lines > 0)
        Ui_DrawWrapped(GFX_TOP, COL_X0 + 2, y, COL_W - 4, LINE_H + 3, SOFT, item->description, lines > 6 ? 6 : lines);
}

// A frame where the app redraws nothing on the top screen: stars light up and twinkle.
static bool DrawIdle(void)
{
    if (!s_sceneShown || !s_topReady || g_gameCount == 0)
        return false;
    s_frameNow = osGetTime();
    s_rectFrame ^= 1;
    s_rectCount[s_rectFrame] = 0, s_rectsAll[s_rectFrame] = false;
    LightUp();
    for (int eye = 0; eye < Draw_Eyes(); eye++)
    {
        Draw_Eye(eye);
        Draw_Depth(DEPTH_SKY);
        ShowRects();
        ShowTwinkles();
    }
    Draw_Eye(0);
    return true;
}

static bool Animate(int selected, int ms)
{
    (void)ms;
    s_lastSelected = selected;
    // The Store's top screen shows the item highlighted in its list: drawn again when that moves
    // (the app redraws only the list for it).
    if (Section() == SECTION_STORE && !g_picking && s_storeTopShows != (g_count > 0 ? g_selected : -1))
        return true;
    return false;                       // (the stars move in drawIdle's frames)
}

// ---- The bottom screen: the sky's colours with stars of its own, made once; each screen is put
// together in s_bottom over it.

static u8   s_bottomBase[BOTTOM_WIDTH * COLUMN] __attribute__((aligned(4)));
static u8   s_bottom[BOTTOM_WIDTH * COLUMN] __attribute__((aligned(4)));
static bool s_bottomBaseMade;

static Surf BottomSurf(void)
{
    Surf s = { s_bottom, 3, COLUMN, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, 0, SCREEN_HEIGHT };
    return s;
}

static bool s_gridValid, s_libValid;

static Surf BottomCanvas(void)
{
    s_gridValid = s_libValid = false;   // (whatever was in s_bottom is gone)
    if (!s_bottomBaseMade)
    {
        for (int y = 0; y < SCREEN_HEIGHT; y++)
        {
            Color c = BottomBackground(y);
            u8 *p = s_bottomBase + (SCREEN_HEIGHT - 1 - y) * 3;
            p[0] = c.b, p[1] = c.g, p[2] = c.r;
        }
        for (int x = 1; x < BOTTOM_WIDTH; x++)
            memcpy(s_bottomBase + x * COLUMN, s_bottomBase, COLUMN);
        Surf s = { s_bottomBase, 3, COLUMN, 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, 0, SCREEN_HEIGHT };
        static const Color TINTS[3] = { { 255, 255, 255 }, { 200, 216, 255 }, { 255, 236, 210 } };
        s_seed = 23;
        for (int i = 0; i < 150; i++)
        {
            float x = RandomFloat(0, BOTTOM_WIDTH), y = RandomFloat(0, SCREEN_HEIGHT);
            float k = RandomFloat(0, 1), b = k * k * k;
            Color tint = TINTS[Random() % 3];
            StarAt(&s, x, y, 0.35f + 0.8f * b, tint, (int)(70 + 150 * b), 3, tint, b > 0.6f ? 45 : 0);
        }
        s_bottomBaseMade = true;
    }
    memcpy(s_bottom, s_bottomBase, sizeof(s_bottom));
    return BottomSurf();
}

// The bottom screen's image onto the screen (into whatever the app is drawing it into).
static void ShowBottom(void)
{
    Draw_FadeToGradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM, 256, s_bottom);
}

// The rows' looks, worked out once: what goes over the background for a row and its glow, BGRA
// premultiplied, PAD wider all round (columns, each from its bottom row up).
#define LOOK_W          (ROW_W + 2 * PAD)
#define LOOK_H          (ROW_H + 2 * PAD)
static u8   s_rowLook[2][LOOK_W * LOOK_H * 4];
static bool s_rowLookMade[2];

static void MakeRowLook(int selected)
{
    u8 *look = s_rowLook[selected];
    memset(look, 0, sizeof(s_rowLook[0]));
    Surf s = { look, 4, LOOK_H * 4, -PAD, -PAD, LOOK_W, LOOK_H, -PAD, ROW_H + PAD };
    Box b = BoxAt(0, 0, ROW_W, ROW_H, 10);
    b.fill = selected ? ROW_SELECTED : ROW, b.fillA = selected ? 225 : 200;
    if (selected)
        b.glow = GOLD, b.glowW = PAD, b.glowA = 100, b.ring = GOLD, b.ringW = 1.5f, b.ringA = 256;
    else
        b.ring = LABEL, b.ringW = 1, b.ringA = 80;
    DrawBox(&s, &b);
    for (int x = 10; x < ROW_W - 10; x++)               // a faint light along its top
        Plot(&s, x, 1, WHITE, selected ? 34 : 22);
    s_rowLookMade[selected] = true;
}

// A look lookW x lookH (a box PAD inside it all round) with its box's top left at (X, Y) over
// s_bottom, only rows clip0..clip1.
static void ComposeLook(const u8 *look, int lookW, int lookH, int X, int Y, int clip0, int clip1)
{
    for (int lx = 0; lx < lookW; lx++)
    {
        int sx = X - PAD + lx;
        if (sx < 0 || sx >= BOTTOM_WIDTH)
            continue;
        const u8 *l = look + ((size_t)lx * lookH + lookH - 1) * 4;
        for (int ly = 0; ly < lookH; ly++, l -= 4)
        {
            int sy = Y - PAD + ly, a = l[3];
            if (a == 0 || sy < clip0 || sy >= clip1)
                continue;
            u8 *p = s_bottom + sx * COLUMN + (SCREEN_HEIGHT - 1 - sy) * 3;
            int keep = 256 - a - (a >> 7);
            p[0] = (u8)(l[0] + (p[0] * keep >> 8));
            p[1] = (u8)(l[1] + (p[1] * keep >> 8));
            p[2] = (u8)(l[2] + (p[2] * keep >> 8));
        }
    }
}

// A row's look at (X, Y) over s_bottom, only rows clip0..clip1.
static void Compose(int selected, int X, int Y, int clip0, int clip1)
{
    if (!s_rowLookMade[selected])
        MakeRowLook(selected);
    ComposeLook(s_rowLook[selected], LOOK_W, LOOK_H, X, Y, clip0, clip1);
}

static void DrawTabs(const Surf *s)
{
    for (int side = TAB_LEFT; side <= TAB_RIGHT; side++)
        if (g_tabs[side].key != 0)
            PromptPill(s, side == TAB_LEFT ? 8 : BOTTOM_WIDTH - 8, TAB_Y, g_tabs[side].button, g_tabs[side].label,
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
    char text[32];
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
    Draw_RoundRect(GFX_BOTTOM, x, y + at, 3, thumb < 8 ? 8 : thumb, 1, GOLD);
}

static void ListRows(int count, int scroll, int selected)
{
    int first = scroll / ROW_PITCH, y = LIST_TOP - scroll % ROW_PITCH;
    for (int i = first; i < count && y < CLIP_BOTTOM + PAD; i++, y += ROW_PITCH)
        Compose(i == selected, ROW_X, y, CLIP_TOP, CLIP_BOTTOM);
}

// One achievement's row (its look is already drawn).
static void DrawItem(int i, int y)
{
    char text[96], label[24];
    bool unlocked = g_unlocked[i];

    Draw_TrophyScaled(GFX_BOTTOM, ROW_X + 6, y + 6, 44, Ui_AchievementIcon(i, unlocked));
    snprintf(label, sizeof(label), "%u pts", g_points[i]);
    int bx = ROW_X + ROW_W - 8 - BadgeWidth(label);
    Badge(GFX_BOTTOM, bx, y + 6, label, unlocked ? GOLD : DIM);
    if (!unlocked && Ui_Measured(i, false, label, sizeof(label)))
    {
        bx -= BadgeWidth(label) + 4;
        Badge(GFX_BOTTOM, bx, y + 6, label, SOFT);
    }
    else if (!unlocked && g_partsTotal[i] > 0)
    {
        snprintf(label, sizeof(label), "%d/%d", g_partsDone[i], g_partsTotal[i]);
        bx -= BadgeWidth(label) + 4;
        Badge(GFX_BOTTOM, bx, y + 6, label, SOFT);
    }
    if (!unlocked && g_missable[i])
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
    Surf s = BottomCanvas();
    ListRows(g_count, scroll, g_selected);
    DrawTabs(&s);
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

// An achievement done in parts: how many are done, then each part, bright when done (two columns
// when one isn't enough; "and N more" past the room).
static void DrawParts(int i, int x, int y, int width, int bottom)
{
    char text[64];
    int  parts = g_partsTotal[i], first = g_partFirst[i], line = LINE_H + 3;

    snprintf(text, sizeof(text), "Parts: %d of %d done", g_partsDone[i], parts);
    Draw_Text(GFX_BOTTOM, x, y, 1, WHITE, text, 0);
    int top = y + line + 2, rows = (bottom - top) / line;
    if (rows < 1)
        return;
    // Theme API 15: the app scrolls them past the room; in an older app the first ones show, the last
    // place saying how many more there are.
    PartsView v;
    bool more = false;
    if (HAS_PARTS_VIEW)
        API15(Ui_PartsView)(i, rows, top, line, &v);
    else
    {
        PartsView_Make(parts, rows, 0, &v);
        more = v.lines > v.rows;
    }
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
            Ui_Ellipsize(text, sizeof(text), g_partNames[part], columnW - 8);
        Draw_Text(GFX_BOTTOM, x + (k % v.columns) * columnW, top + (k / v.columns) * line, 1,
                  !last && g_partDone[part] ? GOOD : DIM, text, 0);
    }
}

// A dark see-through panel with a faint edge over the bottom screen's sky.
static void BottomPanel(const Surf *s, int x0, int y0, int x1, int y1)
{
    Box panel = BoxAt((float)x0, (float)y0, (float)x1, (float)y1, 10);
    panel.fill = PANEL, panel.fillA = 215, panel.ring = LABEL, panel.ringW = 1, panel.ringA = 100;
    DrawBox(s, &panel);         // (not uniform: the stars under it differ from column to column)
}

static void DrawDetails(void)
{
    char text[64];
    int  i = g_selected;
    bool unlocked = g_unlocked[i];
    const int x = DETAIL_X, y = DETAIL_Y, w = DETAIL_W, h = DETAIL_H;

    Surf s = BottomCanvas();
    BottomPanel(&s, x, y, x + w, y + h);
    if (unlocked)
        Sparkle(&s, x + w - 18.5f, y + 18.5f, 8, LIT, 256);
    DrawTabs(&s);
    ShowBottom();

    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Achievement", 0);
    snprintf(text, sizeof(text), "%d of %d", i + 1, g_count);
    TextRight(GFX_BOTTOM, BOTTOM_WIDTH - 12, 5, 1, SOFT, text);

    Draw_TrophyIcon(GFX_BOTTOM, x + 10, y + 10, Ui_AchievementIcon(i, unlocked));
    int bx = x + 10 + ICON_SIZE + 12;
    int bw = Badge(GFX_BOTTOM, bx, y + 14, unlocked ? "Unlocked" : "Locked", unlocked ? GOOD : DIM);
    if (g_missable[i])
        Badge(GFX_BOTTOM, bx + bw + 4, y + 14, "Missable", unlocked ? DIM : MISSABLE);
    snprintf(text, sizeof(text), "%u points", g_points[i]);
    Draw_Text(GFX_BOTTOM, bx, y + 36, 1, GOLD, text, 0);
    char measured[40];
    if (!unlocked && Ui_Measured(i, true, measured, sizeof(measured)))
    {
        snprintf(text, sizeof(text), "Progress: %s", measured);
        TextRight(GFX_BOTTOM, x + w - 10, y + 36, 1, SOFT, text);
    }
    int ty = Ui_DrawWrapped(GFX_BOTTOM, x + 10, y + 10 + ICON_SIZE + 10, w - 20, LINE_H + 4, WHITE, g_names[i], 3);
    const char *description = g_descriptions[i][0] != '\0' ? g_descriptions[i] : "No description.";
    int bottom = y + h - 8, room = (bottom - (ty + 4)) / (LINE_H + 3);
    ty = Ui_DrawWrapped(GFX_BOTTOM, x + 10, ty + 4, w - 20, LINE_H + 3, SOFT, description, g_partsTotal[i] > 0 && room > 3 ? 3 : room);
    if (g_partsTotal[i] > 0)
        DrawParts(i, x + 10, ty + 6, w - 20, bottom);
    DrawTabsText();
}

// ---- Choosing a game: round icons, 4 across and 2 down a page, the store last

static void DiscAt(int k, int *cx, int *cy)
{
    *cx = GRID_X0 + (k % GRID_COLUMNS) * GRID_DX;
    *cy = GRID_Y0 + (k / GRID_COLUMNS) * GRID_DY;
}

// Where each column of a look box x box (BGRA, columns from the bottom row up) shows: at most two
// stretches (a third and more are joined to the second), from, to, from, to.
static void FindRuns(const u8 *pixels, u8 (*runs)[4], int box)
{
    for (int x = 0; x < box; x++)
    {
        const u8 *column = pixels + x * box * 4;
        int n = 0;
        u8 *run = runs[x];
        run[0] = run[1] = run[2] = run[3] = 0;
        for (int y = 0; y < box; )
        {
            if (column[y * 4 + 3] == 0)
            {
                y++;
                continue;
            }
            int from = y;
            while (y < box && column[y * 4 + 3] != 0)
                y++;
            if (n < 2)
                run[n * 2] = (u8)from, run[n * 2 + 1] = (u8)y, n++;
            else
                run[3] = (u8)y;
        }
    }
}

// Such a look over s_bottom, centred on (cx, cy): only where it shows.
static void ComposeRuns(const u8 *pixels, const u8 (*runs)[4], int box, int cx, int cy)
{
    const int half = box / 2;
    for (int lx = 0; lx < box; lx++)
    {
        int sx = cx - half + lx;
        if (sx < 0 || sx >= BOTTOM_WIDTH)
            continue;
        for (int r = 0; r < 4; r += 2)
        {
            // Rows of the look counted from its bottom, as stored; the screen's rows from its bottom too.
            int from = runs[lx][r], to = runs[lx][r + 1];
            int bottomRow = SCREEN_HEIGHT - 1 - (cy - half + box - 1);     // the look's bottom row on the screen
            const u8 *l = pixels + ((size_t)lx * box + from) * 4;
            for (int ly = from; ly < to; ly++, l += 4)
            {
                int row = bottomRow + ly, a = l[3];
                if (row < 0 || row >= SCREEN_HEIGHT)
                    continue;
                u8 *p = s_bottom + sx * COLUMN + row * 3;
                int keep = 256 - a - (a >> 7);
                p[0] = (u8)(l[0] + (p[0] * keep >> 8));
                p[1] = (u8)(l[1] + (p[1] * keep >> 8));
                p[2] = (u8)(l[2] + (p[2] * keep >> 8));
            }
        }
    }
}

// What goes round a disc (its rings, and when it's chosen its glow and sparkle), worked out once for
// each look and kept: BGRA premultiplied, DISC_BOX square round the disc's centre (columns, each
// from its bottom row up).
#define DISC_BOX        84
#define DISC_LOOKS      12
enum { DISC_EMPTY, DISC_STORE, DISC_GAME, DISC_ALL };     // (DISC_ALL: Home's last, every game)

typedef struct
{
    bool used;
    u32  key, age;
    u8   pixels[DISC_BOX * DISC_BOX * 4];
    u8   run[DISC_BOX][4];      // each column's two stretches that show, from the bottom row: from, to, from, to
} DiscLook;

static DiscLook s_discs[DISC_LOOKS];
static u32      s_discAge;

// sweep: a game's share complete, of 1000.
static const DiscLook *DiscLookFor(int kind, bool chosen, int sweep)
{
    u32 key = (u32)kind | (chosen ? 4u : 0u) | (u32)sweep << 3;
    DiscLook *look = &s_discs[0];
    for (int i = 0; i < DISC_LOOKS; i++)
    {
        if (s_discs[i].used && s_discs[i].key == key)
        {
            s_discs[i].age = ++s_discAge;
            return &s_discs[i];
        }
        if (!s_discs[i].used || s_discs[i].age < look->age)
            look = &s_discs[i];
        if (!s_discs[i].used)
            break;
    }
    look->used = true, look->key = key, look->age = ++s_discAge;
    memset(look->pixels, 0, sizeof(look->pixels));
    const int half = DISC_BOX / 2;
    Surf s = { look->pixels, 4, DISC_BOX * 4, -half, -half, DISC_BOX, DISC_BOX, -half, half };
    if (chosen)
        Glow(&s, 0, 0, 40, GOLD, 105);
    if (kind == DISC_EMPTY)
    {
        Ring(&s, 0, 0, 22, 1, UNLIT, 110, 1, PI / 24);
        Sparkle(&s, 0, 0, 3.5f, UNLIT, 150);
    }
    else if (kind == DISC_STORE)
        Ring(&s, 0, 0, DISC_RING, 2.6f, STORE_RING, 256, 1, 0);
    else if (kind == DISC_ALL)
    {
        // A dark disc with a little cluster of stars, its ring the share of games complete.
        Box disc = BoxAt(-DISC / 2.0f, -DISC / 2.0f, DISC / 2.0f, DISC / 2.0f, DISC / 2.0f);
        disc.fill = PANEL, disc.fillA = 235;
        DrawBox(&s, &disc);
        static const float CLUSTER[7][3] = { { 0, 0, 2.0f }, { -11, -5, 1.4f }, { 10, -8, 1.2f }, { -5, 10, 1.3f },
                                             { 10, 8, 1.0f }, { -1, -14, 1.0f }, { -14, 6, 0.9f } };
        for (int k = 0; k < 7; k++)
            StarAt(&s, CLUSTER[k][0], CLUSTER[k][1], CLUSTER[k][2], k == 0 ? LIT : SOFT, 256, CLUSTER[k][2] * 3.5f, LIT_GLOW, k == 0 ? 110 : 50);
        LineAt(&s, CLUSTER[0][0], CLUSTER[0][1], CLUSTER[1][0], CLUSTER[1][1], 1, 2.5f, LINE, 60);
        LineAt(&s, CLUSTER[0][0], CLUSTER[0][1], CLUSTER[4][0], CLUSTER[4][1], 1, 2.5f, LINE, 60);
        LineAt(&s, CLUSTER[1][0], CLUSTER[1][1], CLUSTER[5][0], CLUSTER[5][1], 1, 2.5f, LINE, 60);
        Ring(&s, 0, 0, DISC_RING, 2.6f, TRACK, 256, 1, 0);
        if (sweep > 0)
            Ring(&s, 0, 0, DISC_RING, 2.6f, chosen ? GOLD : GOLD_SOFT, 256, sweep / 1000.0f, 0);
    }
    else
    {
        Ring(&s, 0, 0, DISC_RING, 2.6f, TRACK, 256, 1, 0);
        if (sweep > 0)
            Ring(&s, 0, 0, DISC_RING, 2.6f, chosen ? GOLD : GOLD_SOFT, 256, sweep / 1000.0f, 0);
    }
    if (chosen)
    {
        Ring(&s, 0, 0, DISC_RING + 4.5f, 1, LIT, 190, 1, 0);
        Sparkle(&s, 22, -22, 7, LIT, 256);
    }
    FindRuns(look->pixels, look->run, DISC_BOX);
    return look;
}

// A disc's look over s_bottom, centred on (cx, cy): only where it shows.
static void ComposeDisc(const DiscLook *look, int cx, int cy)
{
    ComposeRuns(look->pixels, look->run, DISC_BOX, cx, cy);
}

// What the grid's picture in s_bottom was made for: a grid drawn again just the same (the app draws
// both buffers) only shows it again.
typedef struct
{
    int  first, positions, selected, pressed;
    u32  tabKeys[2];
    const char *tabLabels[2];
    u32  looks[GRID_PAGE];
} GridKey;

static GridKey s_gridKey;            // s_bottom holds the grid for it while s_gridValid

static void DrawGrid(int selected)
{
    char text[96];
    int positions = Ui_RowPositions(), page = selected / GRID_PAGE, first = page * GRID_PAGE;
    int pages = (positions + GRID_PAGE - 1) / GRID_PAGE;

    GridKey key;
    memset(&key, 0, sizeof(key));
    key.first = first, key.positions = positions, key.selected = selected, key.pressed = g_tabPressed;
    for (int side = 0; side < 2; side++)
        key.tabKeys[side] = g_tabs[side].key, key.tabLabels[side] = g_tabs[side].label;
    for (int k = 0; k < GRID_PAGE && first + k < positions; k++)
    {
        const Game *g = PositionGame(first + k);
        int kind = IsAllPos(first + k) ? DISC_ALL : g == NULL ? DISC_EMPTY : IsStorePos(first + k) ? DISC_STORE : DISC_GAME;
        int sweep = kind == DISC_GAME && g->total > 0 ? (int)(1000LL * (g->unlocked > g->total ? g->total : g->unlocked) / g->total)
                  : kind == DISC_ALL ? (int)(1000LL * CompleteGames() / g_gameCount) : 0;
        key.looks[k] = (u32)kind | (u32)sweep << 2 | 0x80000000u;
    }
    if (!s_gridValid || memcmp(&key, &s_gridKey, sizeof(key)) != 0)
    {
        Surf s = BottomCanvas();
        for (int k = 0; k < GRID_PAGE && first + k < positions; k++)
        {
            int cx, cy;
            DiscAt(k, &cx, &cy);
            ComposeDisc(DiscLookFor((int)(key.looks[k] & 3), first + k == selected, (int)(key.looks[k] >> 2 & 0x7FF)), cx, cy);
        }
        DrawTabs(&s);
        s_gridKey = key, s_gridValid = true;
    }
    ShowBottom();

    Spaced(GFX_BOTTOM, 12, 5, 160, LABEL, "Star chart", 2);
    if (pages > 1)
        snprintf(text, sizeof(text), "Page %d of %d", page + 1, pages);
    else
        snprintf(text, sizeof(text), g_gameCount == 1 ? "%d game" : "%d games", g_gameCount);
    TextRight(GFX_BOTTOM, BOTTOM_WIDTH - 12, 5, 1, DIM, text);
    for (int k = 0; k < GRID_PAGE && first + k < positions; k++)
    {
        int cx, cy, i = first + k;
        DiscAt(k, &cx, &cy);
        const Game *g = PositionGame(i);
        bool chosen = i == selected;
        if (IsAllPos(i))
        {
            snprintf(text, sizeof(text), "All %d", g_gameCount);
            TextCentred(GFX_BOTTOM, cx - 36, 72, cy + 32, 1, chosen ? WHITE : DIM, text);
            continue;
        }
        if (g == NULL)
            continue;
        DrawDisc(GFX_BOTTOM, g, cx - DISC / 2, cy - DISC / 2, DISC, chosen ? 0 : 40);
        if (IsStorePos(i))
        {
            if (g_coins >= 0)
            {
                snprintf(text, sizeof(text), "%d", g_coins);
                int w = COIN_SIZE + 4 + Draw_TextWidth(text, 1), x = cx - w / 2;
                DrawCoin(GFX_BOTTOM, x, cy + 33);
                Draw_Text(GFX_BOTTOM, x + COIN_SIZE + 4, cy + 32, 1, chosen ? WHITE : DIM, text, 0);
            }
            continue;
        }
        snprintf(text, sizeof(text), "%d/%d", g->unlocked, g->total);
        TextCentred(GFX_BOTTOM, cx - 36, 72, cy + 32, 1, chosen ? WHITE : DIM, text);
    }
    // The chosen one's name, where no prompt is.
    const Game *g = PositionGame(selected);
    bool all = IsAllPos(selected);
    if ((g != NULL || all) && g_tabs[TAB_LEFT].key == 0)
    {
        int right = g_tabs[TAB_RIGHT].key != 0 ? BOTTOM_WIDTH - 8 - (26 + Draw_TextWidth(g_tabs[TAB_RIGHT].label, 1)) - 10 : BOTTOM_WIDTH - 12;
        Ui_Ellipsize(text, sizeof(text), all ? "All games" : IsStorePos(selected) ? "Store" : g->title, right - 12);
        Draw_Text(GFX_BOTTOM, 12, TAB_Y + 2, 1, WHITE, text, 0);
    }
    DrawTabsText();
}

// The position whose disc is at x, y on the page with position game chosen, or -1.
static int DiscUnder(int game, int x, int y)
{
    int first = game / GRID_PAGE * GRID_PAGE;
    for (int k = 0; k < GRID_PAGE; k++)
    {
        int cx, cy;
        DiscAt(k, &cx, &cy);
        if (x >= cx - GRID_DX / 2 && x < cx + GRID_DX / 2 && y >= cy - 36 && y < cy + 42)
            return first + k < Ui_RowPositions() ? first + k : -1;
    }
    return -1;
}

// ---- The Library (theme API 11): a search field and a sort button along the top, every game found
// as a small disc with its ring, 5 across and 3 rows at a time; or the sort and filter sheet.

#define LIB_COLUMNS     5
#define LIB_ROWS        3
#define LIB_X0          36              // the first column's centre
#define LIB_DX          62
#define LIB_Y0          66              // the first row's centre
#define LIB_DY          52
#define LIB_ICON        32
#define LIB_RING        20.5f
#define LIB_BOX         60              // a small disc's look, square round its centre
#define LIB_LOOKS       20
#define TOOL_Y          6               // the search field and the sort button
#define TOOL_H          20
#define SEARCH_X        8
#define SEARCH_W        152
#define SORT_X          166
#define SORT_W          (BOTTOM_WIDTH - 8 - SORT_X)
#define SHEET_X0        10              // the sheet's two columns of lines
#define SHEET_COL_W     144
#define SHEET_GAP       12
#define SHEET_Y         46
#define SHEET_PITCH     30
#define SHEET_H         25

// A box's look (the search field, the sort button, a line of the sheet): see-through navy like the
// rows, gold and glowing when selected; BGRA premultiplied, PAD wider all round.
static void MakeBoxLook(u8 *look, int w, int h, float radius, bool selected)
{
    int lw = w + 2 * PAD, lh = h + 2 * PAD;
    memset(look, 0, (size_t)lw * lh * 4);
    Surf s = { look, 4, lh * 4, -PAD, -PAD, lw, lh, -PAD, h + PAD };
    Box b = BoxAt(0, 0, (float)w, (float)h, radius);
    b.fill = selected ? ROW_SELECTED : ROW, b.fillA = selected ? 225 : 200;
    if (selected)
        b.glow = GOLD, b.glowW = PAD, b.glowA = 100, b.ring = GOLD, b.ringW = 1.5f, b.ringA = 256;
    else
        b.ring = LABEL, b.ringW = 1, b.ringA = 80;
    DrawBox(&s, &b);
}

static u8   s_searchLook[(SEARCH_W + 2 * PAD) * (TOOL_H + 2 * PAD) * 4];
static u8   s_sortLook[(SORT_W + 2 * PAD) * (TOOL_H + 2 * PAD) * 4];
static u8   s_lineLook[2][(SHEET_COL_W + 2 * PAD) * (SHEET_H + 2 * PAD) * 4];
static bool s_toolLooksMade;

static void MakeToolLooks(void)
{
    MakeBoxLook(s_searchLook, SEARCH_W, TOOL_H, TOOL_H / 2.0f, false);
    MakeBoxLook(s_sortLook, SORT_W, TOOL_H, TOOL_H / 2.0f, false);
    MakeBoxLook(s_lineLook[0], SHEET_COL_W, SHEET_H, 8, false);
    MakeBoxLook(s_lineLook[1], SHEET_COL_W, SHEET_H, 8, true);
    s_toolLooksMade = true;
}

// A small disc's look (its ring, and when chosen its glow, outer ring and sparkle; a sparkle when
// complete), kept for the latest LIB_LOOKS: sweep is its share complete, of 1000.
typedef struct
{
    bool used;
    u32  key, age;
    u8   pixels[LIB_BOX * LIB_BOX * 4];
    u8   run[LIB_BOX][4];
} LibLook;

static LibLook s_libLooks[LIB_LOOKS];
static u32     s_libAge;

static const LibLook *LibLookFor(bool chosen, int sweep)
{
    u32 key = (chosen ? 1u : 0u) | (u32)sweep << 1;
    LibLook *look = &s_libLooks[0];
    for (int i = 0; i < LIB_LOOKS; i++)
    {
        if (s_libLooks[i].used && s_libLooks[i].key == key)
        {
            s_libLooks[i].age = ++s_libAge;
            return &s_libLooks[i];
        }
        if (!s_libLooks[i].used || s_libLooks[i].age < look->age)
            look = &s_libLooks[i];
        if (!s_libLooks[i].used)
            break;
    }
    look->used = true, look->key = key, look->age = ++s_libAge;
    memset(look->pixels, 0, sizeof(look->pixels));
    const int half = LIB_BOX / 2;
    Surf s = { look->pixels, 4, LIB_BOX * 4, -half, -half, LIB_BOX, LIB_BOX, -half, half };
    if (chosen)
        Glow(&s, 0, 0, 29, GOLD, 105);
    Ring(&s, 0, 0, LIB_RING, 2.2f, TRACK, 256, 1, 0);
    if (sweep > 0)
        Ring(&s, 0, 0, LIB_RING, 2.2f, chosen ? GOLD : GOLD_SOFT, 256, sweep / 1000.0f, 0);
    if (chosen)
        Ring(&s, 0, 0, LIB_RING + 3.5f, 1, LIT, 190, 1, 0);
    if (chosen || sweep >= 1000)
        Sparkle(&s, 16, -16, chosen ? 6 : 4.5f, chosen ? LIT : GOLD, 256);
    FindRuns(look->pixels, look->run, LIB_BOX);
    return look;
}

static int Sweep(const Game *g)
{
    return g->total > 0 ? (int)(1000LL * (g->unlocked > g->total ? g->total : g->unlocked) / g->total) : 0;
}

static void LibCell(int k, int *cx, int *cy)
{
    *cx = LIB_X0 + (k % LIB_COLUMNS) * LIB_DX;
    *cy = LIB_Y0 + (k / LIB_COLUMNS) * LIB_DY;
}

// A game with no icon (a game card that isn't in): its initials on a disc.
static void DrawInitials(const Game *g, int x, int y, int size, bool chosen)
{
    char initials[3] = { 0 };
    int  n = 0;
    for (const char *c = g->title; *c != '\0' && n < 2; c++)
    {
        bool start = c == g->title || c[-1] == ' ' || c[-1] == ':' || c[-1] == '-';
        if (start && ((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || (unsigned char)*c >= 0xC0))
            initials[n++] = *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c;
    }
    Draw_RoundRect(GFX_BOTTOM, x, y, size, size, size / 2, chosen ? ROW_SELECTED : ROW);
    TextCentred(GFX_BOTTOM, x, size, y + (size - LINE_H) / 2, 1, chosen ? WHITE : SOFT, initials);
}

// What the Library's picture in s_bottom was made for (drawn again just the same: only shown again).
typedef struct
{
    int  top, count, selected, pressed, sheet, cursor, sort, show;
    u32  tabKeys[2];
    const char *tabLabels[2];
    u32  looks[LIB_COLUMNS * LIB_ROWS];
} LibKey;

static LibKey s_libKey;

static void DrawLibrarySheet(void)
{
    char text[32];
    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Sort and filter", 0);
    int count = API11_DATA(g_libraryCount);
    snprintf(text, sizeof(text), count == 1 ? "%d game" : "%d games", count);
    TextRight(GFX_BOTTOM, BOTTOM_WIDTH - 12, 5, 1, DIM, text);
    for (int column = 0; column < 2; column++)
    {
        int x = SHEET_X0 + column * (SHEET_COL_W + SHEET_GAP), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
        Spaced(GFX_BOTTOM, x + 4, 27, x + SHEET_COL_W, LABEL, column == 0 ? "Sort by" : "Show", 2);
        for (int k = 0; k < lines; k++)
        {
            int  y = SHEET_Y + k * SHEET_PITCH;
            bool chosen = column == 0 ? k == API11_DATA(g_librarySort) : k == API11_DATA(g_libraryShow);
            Draw_RoundRing(GFX_BOTTOM, x + 8, y + 6, 13, 13, 6, 2, chosen ? GOLD : DIM, 16);
            if (chosen)
                Draw_RoundRect(GFX_BOTTOM, x + 11, y + 9, 7, 7, 3, GOLD);
            Draw_Text(GFX_BOTTOM, x + 28, y + 6, 1, chosen ? WHITE : SOFT,
                      column == 0 ? API11(Ui_SortName)(k) : API11(Ui_ShowName)(k), 0);
        }
    }
}

static void DrawLibraryTools(void)
{
    char text[64];
    const char *query = API11_DATA(g_libraryQuery);
    bool searched = query[0] != '\0';
    // The search field: a magnifier, then what was searched for and how many games it found, or
    // how many there are to search and the Y button.
    Color glass = searched ? SOFT : DIM;
    int mx = SEARCH_X + 9, my = TOOL_Y + 5;
    Draw_RoundRing(GFX_BOTTOM, mx, my, 9, 9, 4, 2, glass, 16);
    for (int k = 0; k < 3; k++)
        Draw_Rect(GFX_BOTTOM, mx + 7 + k, my + 7 + k, 2, 2, glass);
    int right = SEARCH_X + SEARCH_W - 6;
    if (searched)
    {
        snprintf(text, sizeof(text), "%d of %d", API11_DATA(g_libraryCount), g_gameCount);
        int countX = right - Draw_TextWidth(text, 1);
        Draw_Text(GFX_BOTTOM, countX, TOOL_Y + 3, 1, DIM, text, 0);
        char shown[48];
        Ui_Ellipsize(shown, sizeof(shown), query, countX - 8 - (SEARCH_X + 24));
        Draw_Text(GFX_BOTTOM, SEARCH_X + 24, TOOL_Y + 3, 1, WHITE, shown, 0);
    }
    else
    {
        char shown[48];
        snprintf(text, sizeof(text), g_gameCount == 1 ? "Search %d game" : "Search %d games", g_gameCount);
        Ui_Ellipsize(shown, sizeof(shown), text, right - 14 - 3 - (SEARCH_X + 24));
        Draw_Text(GFX_BOTTOM, SEARCH_X + 24, TOOL_Y + 3, 1, DIM, shown, 0);
        Draw_RoundRect(GFX_BOTTOM, right - 14, TOOL_Y + 3, 14, 14, 7, BUTTON_X);
        TextCentred(GFX_BOTTOM, right - 14, 14, TOOL_Y + 3, 1, WHITE, "Y");
    }
    // The sort button: three bars, then how the games are sorted (and what's shown, if not all).
    static const char *const SHORT[SORT_COUNT] = { "Recent", "Name", "Most done", "Least done", "Points" };
    for (int k = 0; k < 3; k++)
        Draw_RoundRect(GFX_BOTTOM, SORT_X + 8, TOOL_Y + 5 + 4 * k, 10 - 3 * k, 2, 1, SOFT);
    int sort = API11_DATA(g_librarySort), show = API11_DATA(g_libraryShow);
    sort = sort >= 0 && sort < SORT_COUNT ? sort : 0;
    if (show != SHOW_ALL)
        snprintf(text, sizeof(text), "%s \xB7 %s", SHORT[sort], API11(Ui_ShowName)(show));
    else
        snprintf(text, sizeof(text), "%s", SHORT[sort]);
    char label[64];
    Ui_Ellipsize(label, sizeof(label), text, SORT_W - 29);
    Draw_Text(GFX_BOTTOM, SORT_X + 22, TOOL_Y + 3, 1, SOFT, label, 0);
}

static void DrawLibraryBottom(void)
{
    int count = API11_DATA(g_libraryCount), top = API11_DATA(g_libraryTop), selected = API11_DATA(g_librarySelected);
    bool sheet = API11_DATA(g_sortOpen);
    const int *library = API11_DATA(g_library);

    LibKey key;
    memset(&key, 0, sizeof(key));
    key.top = top, key.count = count, key.selected = selected, key.pressed = g_tabPressed, key.sheet = sheet;
    key.cursor = sheet ? API11_DATA(g_sortCursor) : -1;
    for (int side = 0; side < 2; side++)
        key.tabKeys[side] = g_tabs[side].key, key.tabLabels[side] = g_tabs[side].label;
    if (!sheet)
        for (int k = 0; k < LIB_COLUMNS * LIB_ROWS; k++)
        {
            int i = top * LIB_COLUMNS + k;
            if (i < count)
                key.looks[k] = (u32)Sweep(&g_games[library[i]]) << 1 | (i == selected ? 1u : 0u) | 0x80000000u;
        }
    if (!s_libValid || memcmp(&key, &s_libKey, sizeof(key)) != 0)
    {
        if (!s_toolLooksMade)
            MakeToolLooks();
        Surf s = BottomCanvas();
        if (sheet)
        {
            for (int column = 0; column < 2; column++)
                for (int k = 0; k < (column == 0 ? SORT_COUNT : SHOW_COUNT); k++)
                {
                    int line = column == 0 ? k : SORT_COUNT + k;
                    ComposeLook(s_lineLook[line == key.cursor], SHEET_COL_W + 2 * PAD, SHEET_H + 2 * PAD,
                                SHEET_X0 + column * (SHEET_COL_W + SHEET_GAP), SHEET_Y + k * SHEET_PITCH, 0, SCREEN_HEIGHT);
                }
        }
        else
        {
            ComposeLook(s_searchLook, SEARCH_W + 2 * PAD, TOOL_H + 2 * PAD, SEARCH_X, TOOL_Y, 0, SCREEN_HEIGHT);
            ComposeLook(s_sortLook, SORT_W + 2 * PAD, TOOL_H + 2 * PAD, SORT_X, TOOL_Y, 0, SCREEN_HEIGHT);
            for (int k = 0; k < LIB_COLUMNS * LIB_ROWS; k++)
            {
                if (key.looks[k] == 0)
                    continue;
                int cx, cy;
                LibCell(k, &cx, &cy);
                const LibLook *look = LibLookFor((key.looks[k] & 1) != 0, (int)(key.looks[k] >> 1 & 0x7FF));
                ComposeRuns(look->pixels, look->run, LIB_BOX, cx, cy);
            }
        }
        DrawTabs(&s);
        s_libKey = key, s_libValid = true;
    }
    ShowBottom();

    if (sheet)
        DrawLibrarySheet();
    else
    {
        DrawLibraryTools();
        if (count == 0)
        {
            const char *hint = API11_DATA(g_libraryQuery)[0] != '\0' ? "B clears the search." : "SELECT changes what's shown.";
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 100, 1, WHITE, "No games match.");
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 118, 1, DIM, hint);
        }
        for (int k = 0; k < LIB_COLUMNS * LIB_ROWS; k++)
        {
            int i = top * LIB_COLUMNS + k;
            if (i >= count)
                break;
            int cx, cy;
            LibCell(k, &cx, &cy);
            const Game *g = &g_games[library[i]];
            bool chosen = i == selected;
            if (g->hasIcon)
                Draw_IconScaled(GFX_BOTTOM, cx - LIB_ICON / 2, cy - LIB_ICON / 2, LIB_ICON, LIB_ICON / 2, g->icon, chosen ? 0 : 40, NULL, 0);
            else
                DrawInitials(g, cx - LIB_ICON / 2, cy - LIB_ICON / 2, LIB_ICON, chosen);
        }
        // Where these rows are among them all.
        int rows = (count + LIB_COLUMNS - 1) / LIB_COLUMNS;
        if (rows > LIB_ROWS)
        {
            const int x = BOTTOM_WIDTH - 6, y = LIB_Y0 - LIB_DY / 2 + 2, h = LIB_ROWS * LIB_DY - 4;
            Draw_RoundRect(GFX_BOTTOM, x, y, 3, h, 1, TRACK);
            int thumb = h * LIB_ROWS / rows, at = (h - thumb) * top / (rows - LIB_ROWS);
            Draw_RoundRect(GFX_BOTTOM, x, y + at, 3, thumb < 8 ? 8 : thumb, 1, GOLD);
        }
    }
    DrawTabsText();
}

// What's at x, y on the Library's bottom screen (theme.h ThemeSections.libraryAt).
static int LibraryAt(int x, int y)
{
    if (API11_DATA(g_sortOpen))
    {
        for (int column = 0; column < 2; column++)
        {
            int left = SHEET_X0 + column * (SHEET_COL_W + SHEET_GAP), lines = column == 0 ? SORT_COUNT : SHOW_COUNT;
            for (int k = 0; k < lines; k++)
            {
                int top = SHEET_Y + k * SHEET_PITCH;
                if (x >= left && x < left + SHEET_COL_W && y >= top - 2 && y < top + SHEET_H + 3)
                    return column == 0 ? k : SORT_COUNT + k;
            }
        }
        return LIBRARY_TAP_NONE;
    }
    if (y >= TOOL_Y - 3 && y < TOOL_Y + TOOL_H + 3)
        return x < (SEARCH_X + SEARCH_W + SORT_X) / 2 ? LIBRARY_TAP_SEARCH : LIBRARY_TAP_SORT;
    int left = LIB_X0 - LIB_DX / 2, top = LIB_Y0 - LIB_DY / 2;
    if (x >= left && x < left + LIB_COLUMNS * LIB_DX && y >= top && y < top + LIB_ROWS * LIB_DY)
    {
        int i = (API11_DATA(g_libraryTop) + (y - top) / LIB_DY) * LIB_COLUMNS + (x - left) / LIB_DX;
        return i < API11_DATA(g_libraryCount) ? i : LIBRARY_TAP_NONE;
    }
    return LIBRARY_TAP_NONE;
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
    Surf s = BottomCanvas();
    if (g_count > 0)
        ListRows(g_count, scroll, g_selected);
    else if (loaded)
        BottomPanel(&s, 8, LIST_TOP + 10, BOTTOM_WIDTH - 8, LIST_TOP + 140);
    DrawTabs(&s);
    ShowBottom();

    Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Store", 0);
    if (g_coins >= 0)
        DrawCoins(GFX_BOTTOM, BOTTOM_WIDTH - 12 - DrawCoins(GFX_BOTTOM, 0, 0, GOLD, false), 5, GOLD, true);
    if (g_count == 0)
    {
        if (loaded)
        {
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, LIST_TOP + 22, 2, WHITE, "Nothing for sale yet");
            int y = CentredWrapped(GFX_BOTTOM, 30, LIST_TOP + 60, BOTTOM_WIDTH - 60, 16, 1, SOFT,
                                   "Things to spend your Play Coins on will show up here in an update.", 4);
            snprintf(text, sizeof(text), "Achievements earn %d for every %d points.", REWARD_COINS, REWARD_POINTS);
            CentredWrapped(GFX_BOTTOM, 30, y + 6, BOTTOM_WIDTH - 60, 16, 1, DIM, text, 3);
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

static void DrawBottom(int game, int scroll, bool details, bool loaded)
{
    if (g_picking)
        Theme_PickTaps(&THEME_STARCHART, DiscUnder);       // a tap on a disc chooses it
    if (g_picking)
        DrawGrid(game);
    else if (IsStorePos(game))
        DrawStoreList(scroll, loaded);
    else if (game >= g_gameCount)
    {
        BottomCanvas();
        ShowBottom();
    }
    else if (details)
        DrawDetails();
    else
        DrawList(game, scroll, loaded);
}

// ---- Popups: a dialog over the dimmed top screen, its title in a band

static void DialogButton(int x, int y, int w, const char *button, const char *label)
{
    Draw_RoundRect(GFX_TOP, x, y, w, 24, 12, Mixed(DIALOG_BOTTOM, BUTTON_X, 110));
    Draw_RoundRing(GFX_TOP, x, y, w, 24, 12, 1, LABEL, 9);
    int lw = Draw_TextWidth(label, 1), gx = x + (w - 14 - 6 - lw) / 2;
    Draw_RoundRect(GFX_TOP, gx, y + 5, 14, 14, 7, ButtonColor(button));
    TextCentred(GFX_TOP, gx, 14, y + 6, 1, strcmp(button, "A") == 0 ? KEY_DARK : WHITE, button);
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
        Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, DIALOG_BOTTOM, BG_BOTTOM);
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
    Color band = t.problem ? Mixed(DIALOG_TOP, BAD, 170) : Mixed(DIALOG_TOP, BUTTON_X, 150);
    Draw_RoundRect(GFX_TOP, x, y, w, 26, 12, band);
    Draw_Rect(GFX_TOP, x, y + 13, w, 13, band);
    Draw_RoundRing(GFX_TOP, x, y, w, h, 12, 1, t.problem ? BAD : GOLD, 9);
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
        Bar(GFX_TOP, x + 24, ly + 6, w - 48, 7, t.done, t.total, GOLD, TRACK);

    const int bw = 130, by = y + h - 34;
    if (t.buttonA != NULL && t.buttonB != NULL)
    {
        DialogButton(TOP_WIDTH / 2 - 8 - bw, by, bw, "B", t.buttonB);
        DialogButton(TOP_WIDTH / 2 + 8, by, bw, "A", t.buttonA);
    }
    else if (t.buttonA != NULL)
        DialogButton((TOP_WIDTH - bw) / 2, by, bw, "A", t.buttonA);
}

// ---- The share screen: the image framed in gold over the sky, the QR code on a pale card below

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

static void PlainSky(void)
{
    if (!s_skyMade)
        MakeSky();
    Draw_Hero(s_sky, 256, DEPTH_SKY);
}

static void DrawShareTop(void)
{
    s_sceneShown = false;
    static u8 shown[SHARE_SHOWN * SHARE_SHOWN * 3];
    ShareView v;
    Share_View(&v);
    ReadClock();
    PlainSky();
    Draw_Depth(0);
    DrawStatus();
    const int x = (TOP_WIDTH - SHARE_SHOWN) / 2, y = 20 + (SCREEN_HEIGHT - 20 - SHARE_SHOWN) / 2;
    Draw_RoundRect(GFX_TOP, x - 6, y - 6, SHARE_SHOWN + 12, SHARE_SHOWN + 12, 10, PANEL);
    Draw_RoundRing(GFX_TOP, x - 6, y - 6, SHARE_SHOWN + 12, SHARE_SHOWN + 12, 10, 2, GOLD, 14);
    ScaleImage(v.preview, SHARE_PREVIEW, shown, SHARE_SHOWN);
    Draw_Image(GFX_TOP, x, y, SHARE_SHOWN, SHARE_SHOWN, shown);
}

static void DrawShareBottom(void)
{
    ShareView v;
    Share_View(&v);
    Color tone = v.tone == SHARE_GOOD ? GOOD : v.tone == SHARE_BAD ? BAD : SOFT;
    const int width = BOTTOM_WIDTH - 40;

    Surf s = BottomCanvas();
    DrawTabs(&s);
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
            Draw_RoundRect(GFX_BOTTOM, x - 3, y - 3, box + 6, box + 6, 8, GOLD);
            Draw_RoundRect(GFX_BOTTOM, x - 1, y - 1, box + 2, box + 2, 6, QR_LIGHT);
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
            CentredWrapped(GFX_BOTTOM, 20, 84, width, 16, 1, SOFT, "There wasn't enough memory for it.", 3);
            break;
        default:
        {
            bool failed = v.state == SHARE_SERVER_FAILED;
            TextCentred(GFX_BOTTOM, 0, BOTTOM_WIDTH, 34, 2, WHITE, failed ? "Couldn't start sharing" : "No Wi-Fi connection");
            int y = CentredWrapped(GFX_BOTTOM, 20, 76, width, 16, 1, SOFT, failed ?
                                   "See /achievements/share.log for why." :
                                   "Connect the 3DS to Wi-Fi to send the image to your phone. It's sent from the 3DS "
                                   "itself, so the phone must be on the same network.", 6);
            y = CentredWrapped(GFX_BOTTOM, 20, y + 12, width, 16, 1, WHITE, "Press A to save it to the SD card instead.", 3);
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
    s_sceneShown = false;
    UiSetting set;
    Ui_Setting(item, &set);
    ReadClock();
    PlainSky();
    Draw_Depth(DEPTH_SKY);
    DrawStatus();
    DrawVersion();
    Draw_Depth(DEPTH_TEXT);
    const int x = 16, y = 30, w = TOP_WIDTH - 32, h = 178;
    Draw_RoundRect(GFX_TOP, x, y, w, h, 12, PANEL);
    Draw_RoundRing(GFX_TOP, x, y, w, h, 12, 1, LABEL, 8);
    if (g_menu == MENU_THEMES && DrawPreviewAt(false, item, x + 16, y + (h - PREVIEW_H) / 2))
    {
        // A theme: its picture, its name, whether it's in use and what it is beside it.
        const int tx = x + 16 + PREVIEW_W + 18, tw = x + w - 14 - tx;
        int ty = Ui_DrawWrappedScaled(GFX_TOP, tx, y + 14, tw, 2 * LINE_H, 2, WHITE, set.name, 2) + 8;
        if (set.value[0] != '\0')
        {
            Badge(GFX_TOP, tx, ty, set.value, GOLD);
            ty += 24;
        }
        Ui_DrawWrapped(GFX_TOP, tx, ty + 2, tw, LINE_H + 3, SOFT, set.description, (y + h - 10 - ty) / (LINE_H + 3));
        return;
    }
    Draw_Text(GFX_TOP, x + 14, y + 14, 2, WHITE, set.name, 0);
    if (set.value[0] != '\0')
    {
        int bw = BadgeWidth(set.value);
        Badge(GFX_TOP, x + w - 14 - bw, y + 20, set.value, set.on ? GOLD : DIM);
    }
    Ui_DrawWrapped(GFX_TOP, x + 14, y + 56, w - 28, LINE_H + 5, SOFT, set.description, 6);
}

static void DrawSettingsBottom(int item)
{
    const int count = Ui_MenuCount();
    // Scrolled in pixels where the app says so (theme API 14: a drag moves the rows with the
    // stylus), else by whole lines.
    const int scroll = HAS_SCROLL_PIXELS ? MENU_SCROLL_PIXELS : g_menuScroll * ROW_PITCH;
    Surf s = BottomCanvas();
    for (int i = scroll / ROW_PITCH; i < count && LIST_TOP + i * ROW_PITCH - scroll < CLIP_BOTTOM; i++)
        Compose(i == item, ROW_X, LIST_TOP + i * ROW_PITCH - scroll, CLIP_TOP, CLIP_BOTTOM);
    DrawTabs(&s);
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
            Badge(GFX_BOTTOM, right - bw, y + 7, set.value, set.on ? GOLD : DIM);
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

// ---- In games (the tracker's banner and list, theme.h ThemeOverlay), laid out as the bottom screen
// here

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
        case OV_BADGE_PROGRESS:         return SOFT;
        case OV_BADGE_MISSABLE:         return MISSABLE;
        case OV_BADGE_UNLOCKED:         return GOOD;
        default:                        return DIM;
    }
}

static void OverlayLayoutStar(OverlayLayout *l)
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
                             .radius = 1, .minThumb = 8, .always = 0, .track = Ov(TRACK), .thumb = Ov(GOLD) };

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
    d->partsHeading = Ov(WHITE), d->partDone = Ov(GOOD), d->partOpen = Ov(DIM), d->measured = Ov(SOFT);
    snprintf(d->pointsFormat, sizeof(d->pointsFormat), "%%1 points");
    OvSetText(&d->texts[0], "%1 of %2", OV_SHOW_POSITION, OV_RIGHT, BOTTOM_WIDTH - 12, 5, SOFT);

    l->blocked = (OvBlocked){ .iconY = -1, .titleY = DETAIL_Y + 82, .textY = DETAIL_Y + 106, .width = DETAIL_W - 32,
                              .lineH = LINE_H + 4, .gap = 6, .title = Ov(WHITE), .text = Ov(SOFT) };
    l->banner = (OvBanner){ .titleX = 40, .titleY = 3, .textX = 40, .textY = 15, .right = BOTTOM_WIDTH - 17, .gap = 6,
                            .title = Ov(GOLD), .text = Ov(WHITE), .rightText = Ov(GOLD) };
    for (int s = 0; s < OV_BADGES; s++)
        l->badges[s] = (OvBadge){ .padLeft = 6, .padRight = 6, .textDy = 1, .text = Ov(BadgeColor(s)) };
}

// The whole bottom screen in grey `under`, for a piece drawn over what's there.
static Surf UnderCanvas(int under)
{
    s_gridValid = s_libValid = false;
    memset(s_bottom, under, sizeof(s_bottom));
    return BottomSurf();
}

static void OverlayDrawStar(int piece, int arg, int x, int y, int w, int under)
{
    Surf s;
    switch (piece)
    {
        case OVERLAY_PIECE_LIST:
            s = BottomCanvas();
            DrawTabs(&s);
            ShowBottom();
            DrawTabsText();
            break;
        case OVERLAY_PIECE_DETAILS:
        case OVERLAY_PIECE_BLOCKED:
            s = BottomCanvas();
            BottomPanel(&s, DETAIL_X, DETAIL_Y, DETAIL_X + DETAIL_W, DETAIL_Y + DETAIL_H);
            if (piece == OVERLAY_PIECE_BLOCKED)
            {
                Glow(&s, BOTTOM_WIDTH / 2.0f, DETAIL_Y + 44, 26, UNLIT, 60);
                Sparkle(&s, BOTTOM_WIDTH / 2.0f, DETAIL_Y + 44, 18, UNLIT, 200);
            }
            DrawTabs(&s);
            ShowBottom();
            if (piece == OVERLAY_PIECE_DETAILS)
                Draw_Text(GFX_BOTTOM, 12, 5, 1, WHITE, "Achievement", 0);
            DrawTabsText();
            break;
        case OVERLAY_PIECE_ROW:
            UnderCanvas(under);
            Compose(arg != 0, ROW_X, y, 0, SCREEN_HEIGHT);
            ShowBottom();
            break;
        case OVERLAY_PIECE_BADGE:
            Draw_RoundRect(GFX_BOTTOM, x, y, w, 15, 7, Mixed(PANEL, BadgeColor(arg), 50));
            Draw_RoundRing(GFX_BOTTOM, x, y, w, 15, 7, 1, BadgeColor(arg), 12);
            break;
        case OVERLAY_PIECE_BANNER:      // a strip of night sky with a star at its left
        {
            const int x0 = 8, x1 = BOTTOM_WIDTH - 8, y0 = 1, y1 = OVERLAY_BANNER_H;
            s = UnderCanvas(under);
            for (int px = x0; px < x1; px++)
                for (int py = y0; py < y1; py++)
                {
                    float cover = Clamp01(0.5f - BoxDistance(px + 0.5f, py + 0.5f, x0, y0, x1, y1, 10));
                    if (cover > 0)
                        Mix(SurfAt(&s, px, py), Lerp(DIALOG_TOP, BG_BOTTOM, py - y0, y1 - y0), (int)(236 * cover));
                }
            Box edge = BoxAt(x0, y0, x1, y1, 10);
            edge.ring = GOLD, edge.ringW = 1, edge.ringA = 130;
            DrawBox(&s, &edge);
            s_seed = 5;
            for (int i = 0; i < 26; i++)
            {
                float sx = RandomFloat(x0 + 40, x1 - 6), sy = RandomFloat(y0 + 3, y1 - 3);
                StarAt(&s, sx, sy, 0.45f, SOFT, (int)RandomFloat(40, 110), 0, SOFT, 0);
            }
            Glow(&s, 23, 15.5f, 13, GOLD, 70);
            Sparkle(&s, 23, 15.5f, 9.5f, LIT, 256);
            ShowBottom();
            break;
        }
    }
}

static const ThemeOverlay OVERLAY_STAR = { OverlayLayoutStar, OverlayDrawStar };

static const ThemeSections SECTIONS_STAR =
{
    .libraryColumns = LIB_COLUMNS,
    .libraryRows = LIB_ROWS,
    .drawLibraryTop = DrawLibraryTop,
    .drawStoreTop = DrawStoreTop,
    .drawLibraryBottom = DrawLibraryBottom,
    .libraryAt = LibraryAt,
};

// ---- The rest

static void DrawLoading(void)
{
    Draw_Gradient(GFX_TOP, 0, SCREEN_HEIGHT, DIALOG_BOTTOM, BG_BOTTOM);
    Draw_Gradient(GFX_BOTTOM, 0, SCREEN_HEIGHT, BG_TOP, BG_BOTTOM);
    TextCentred(GFX_TOP, 0, TOP_WIDTH, (SCREEN_HEIGHT - LINE_H) / 2, 1, SOFT, "Loading...");
}

static void Reset(void)
{
    Theme_SetFlags(&THEME_STARCHART, THEME_FLAG_NO_BACKGROUND);
    Theme_SetOverlay(&THEME_STARCHART, &OVERLAY_STAR);
    if (HAS_SECTIONS)
        API11(Theme_SetSections)(&THEME_STARCHART, &SECTIONS_STAR);    // Home, the Library and the Store
    s_figurePos = -2;                   // (the games may have changed)
    s_lastSelected = 0;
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

#define STAR_DESCRIPTION    "A night sky where each game is a constellation, and every unlock lights one of its stars."

const Theme THEME_STARCHART =
{
    .id = "starchart",
    .name = "Star Chart",
    .description = STAR_DESCRIPTION,
    .font = DRAW_FONT_INTER,
    .listTop = LIST_TOP,
    .listHeight = LIST_ROWS * ROW_PITCH,
    .boxHeight = ROW_PITCH,
    .tabWidth = TAB_TAP_W,
    .tabTop = TAB_TAP_TOP,
    .minPositions = GRID_PAGE,
    .gameList = true,
    .pickColumns = GRID_COLUMNS,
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

THEME_MODULE_DEFINE(THEME_STARCHART, "starchart", "Star Chart", STAR_DESCRIPTION)
