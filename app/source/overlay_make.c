// The theme in use's look in games, for the tracker (overlay_make.h, overlay_theme.h): every piece is
// drawn with the theme's own drawing into a picture of the bottom screen, twice for the pieces that go
// over something (once on black, once on white: the black one is the piece's colour already
// multiplied by how much it covers, and how far white shows through is how see-through it is), then
// cut to what it covers and packed: each picture by columns of segments, every different segment and
// run of segments kept once.
#include "overlay_make.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw.h"
#include "overlay_theme.h"
#include "theme.h"
#include "ui.h"

#ifndef OVERLAY_MAKE_FILE
#define OVERLAY_MAKE_FILE   "sdmc:" OVERLAY_THEME_FILE
#endif
#ifndef APP_VERSION
#define APP_VERSION         "?"
#endif

#define SHOT_BYTES      (BOTTOM_WIDTH * SCREEN_HEIGHT * 3)
#define ROW_Y           96              // a row is drawn with its top here to be cut out
#define BADGE_X         100             // and a badge here, this wide
#define BADGE_Y         100
#define BADGE_W         64
#define SEGMENT_BYTES   (OVERLAY_SEGMENT_ROWS * 4)
#define HASH_SLOTS      16384           // power of two, well above the segments and runs a pack has

// The two pictures a piece is drawn into (framebuffer order: columns, each bottom row first, BGR).
static u8 *s_black, *s_white;

static inline const u8 *Shot(const u8 *shot, int x, int y)
{
    return shot + (x * SCREEN_HEIGHT + (SCREEN_HEIGHT - 1 - y)) * 3;
}

// Draws a piece into s_black (on black) and, unless it sets every pixel, s_white (on white).
static void DrawPiece(const ThemeOverlay *ov, int piece, int arg, int x, int y, int w, bool over)
{
    memset(s_black, 0, SHOT_BYTES);
    Draw_Into(GFX_BOTTOM, s_black);
    ov->draw(piece, arg, x, y, w, 0);
    Draw_Into(GFX_BOTTOM, NULL);
    if (!over)
        return;
    memset(s_white, 255, SHOT_BYTES);
    Draw_Into(GFX_BOTTOM, s_white);
    ov->draw(piece, arg, x, y, w, 255);
    Draw_Into(GFX_BOTTOM, NULL);
}

// Pixel (x, y) of the piece just drawn as r g b t. opaque: drawn once, nothing shows through.
static void PiecePixel(int x, int y, bool opaque, u8 *out)
{
    const u8 *b = Shot(s_black, x, y);
    out[0] = b[2], out[1] = b[1], out[2] = b[0];
    if (opaque)
    {
        out[3] = 0;
        return;
    }
    const u8 *w = Shot(s_white, x, y);
    int t = ((w[0] - b[0]) + (w[1] - b[1]) + (w[2] - b[2]) + 1) / 3;
    out[3] = (u8)(t < 0 ? 0 : t > 255 ? 255 : t);
    // The tracker works out rgb + under * share / 256 (share = t + t / 128) without checking it stays
    // under 256 (a banner repair races the game's next frame): each colour is kept low enough.
    int share = out[3] + (out[3] >> 7), most = 255 - ((255 * share) >> 8);
    for (int c = 0; c < 3; c++)
        out[c] = (u8)(out[c] > most ? most : out[c]);
}

// Whether the piece just drawn (over black and white) covers pixel (x, y) at all.
static bool Covered(int x, int y)
{
    const u8 *b = Shot(s_black, x, y), *w = Shot(s_white, x, y);
    return b[0] | b[1] | b[2] || (w[0] & w[1] & w[2]) != 255;
}

// ---- A pack being made

typedef struct
{
    u8     *segments;           // SEGMENT_BYTES each
    u32     segmentCount, segmentRoom;
    u16    *columns;            // runs of segment numbers
    u32     columnCount, columnRoom;
    s32    *segmentSlots;       // hash -> segment number + 1
    s32    *runSlots;           // hash -> run start + 1 (with its length in runLength)
    u8     *runLength;
    OvImage images[OV_IMAGES];
    u16    *xmaps[OV_IMAGES];
    bool    failed;             // out of memory
} Pack;

static u32 Hash(const u8 *bytes, u32 n)
{
    u32 h = 2166136261u;
    for (u32 i = 0; i < n; i++)
        h = (h ^ bytes[i]) * 16777619u;
    return h;
}

static bool Grow(void **p, u32 *room, u32 need, u32 unit)
{
    if (need <= *room)
        return true;
    u32 room2 = *room ? *room * 2 : 256;
    while (room2 < need)
        room2 *= 2;
    void *q = realloc(*p, (size_t)room2 * unit);
    if (q == NULL)
        return false;
    *p = q;
    *room = room2;
    return true;
}

// The number of segment seg (kept once).
static u16 SegmentNumber(Pack *pk, const u8 *seg)
{
    u32 h = Hash(seg, SEGMENT_BYTES) & (HASH_SLOTS - 1);
    for (;; h = (h + 1) & (HASH_SLOTS - 1))
    {
        s32 n = pk->segmentSlots[h];
        if (n == 0)
            break;
        if (memcmp(pk->segments + (n - 1) * SEGMENT_BYTES, seg, SEGMENT_BYTES) == 0)
            return (u16)(n - 1);
    }
    if (pk->segmentCount >= 0xFFFF || pk->segmentCount >= HASH_SLOTS / 2 ||
        !Grow((void **)&pk->segments, &pk->segmentRoom, pk->segmentCount + 1, SEGMENT_BYTES))
    {
        pk->failed = true;
        return 0;
    }
    memcpy(pk->segments + pk->segmentCount * SEGMENT_BYTES, seg, SEGMENT_BYTES);
    pk->segmentSlots[h] = (s32)++pk->segmentCount;
    return (u16)(pk->segmentCount - 1);
}

// Where run[0..n) starts in columns (kept once).
static u16 RunStart(Pack *pk, const u16 *run, u32 n)
{
    u32 h = Hash((const u8 *)run, n * 2) & (HASH_SLOTS - 1);
    for (;; h = (h + 1) & (HASH_SLOTS - 1))
    {
        s32 at = pk->runSlots[h];
        if (at == 0)
            break;
        if (pk->runLength[h] == n && memcmp(pk->columns + (at - 1), run, n * 2) == 0)
            return (u16)(at - 1);
    }
    if (pk->columnCount + n > 0xFFFF || !Grow((void **)&pk->columns, &pk->columnRoom, pk->columnCount + n, 2))
    {
        pk->failed = true;
        return 0;
    }
    memcpy(pk->columns + pk->columnCount, run, n * 2);
    pk->runSlots[h] = (s32)pk->columnCount + 1;
    pk->runLength[h] = (u8)n;
    pk->columnCount += n;
    return (u16)(pk->columnCount - n);
}

// Adds picture `image`: the piece just drawn, rows y0..y0+h of columns x0..x0+w, placed (ox, oy) from
// where it goes.
static void AddImage(Pack *pk, int image, int x0, int y0, int w, int h, int ox, int oy, bool opaque)
{
    u32 runs = (h + OVERLAY_SEGMENT_ROWS - 1) / OVERLAY_SEGMENT_ROWS;
    u16 run[OVERLAY_SCREEN_H / OVERLAY_SEGMENT_ROWS + 1];
    u16 *xmap = malloc((size_t)w * 2);
    if (xmap == NULL)
    {
        pk->failed = true;
        return;
    }
    for (int x = 0; x < w; x++)
    {
        for (u32 k = 0; k < runs; k++)
        {
            u8 seg[SEGMENT_BYTES];
            memset(seg, 0, sizeof(seg));
            for (int r = 0; r < OVERLAY_SEGMENT_ROWS; r++)
            {
                int y = (int)k * OVERLAY_SEGMENT_ROWS + r;
                if (y < h)
                    PiecePixel(x0 + x, y0 + y, opaque, seg + r * 4);
                else
                    seg[r * 4 + 3] = 255;       // past the picture: nothing
            }
            run[k] = SegmentNumber(pk, seg);
        }
        xmap[x] = RunStart(pk, run, runs);
    }
    pk->images[image] = (OvImage){ (s16)ox, (s16)oy, (u16)w, (u16)h, 0 };
    pk->xmaps[image] = xmap;
}

// Adds the piece just drawn (over black and white) cut to what it covers in rows y0..y1, placed
// relative to (px, py). False if it covers nothing.
static bool AddCovered(Pack *pk, int image, int y0, int y1, int px, int py)
{
    int minX = BOTTOM_WIDTH, maxX = -1, minY = y1, maxY = -1;
    for (int x = 0; x < BOTTOM_WIDTH; x++)
        for (int y = y0; y < y1; y++)
            if (Covered(x, y))
            {
                minX = x < minX ? x : minX, maxX = x > maxX ? x : maxX;
                minY = y < minY ? y : minY, maxY = y > maxY ? y : maxY;
            }
    if (maxX < 0)
        return false;
    AddImage(pk, image, minX, minY, maxX - minX + 1, maxY - minY + 1, minX - px, minY - py, false);
    return true;
}

static void FreePack(Pack *pk)
{
    free(pk->segments);
    free(pk->columns);
    free(pk->segmentSlots);
    free(pk->runSlots);
    free(pk->runLength);
    for (int i = 0; i < OV_IMAGES; i++)
        free(pk->xmaps[i]);
    memset(pk, 0, sizeof(*pk));
}

static bool StartPack(Pack *pk)
{
    memset(pk, 0, sizeof(*pk));
    pk->segmentSlots = calloc(HASH_SLOTS, sizeof(s32));
    pk->runSlots = calloc(HASH_SLOTS, sizeof(s32));
    pk->runLength = calloc(HASH_SLOTS, 1);
    return pk->segmentSlots != NULL && pk->runSlots != NULL && pk->runLength != NULL;
}

// ---- Writing

typedef struct
{
    u8     *p;
    u32     size, room;
    bool    failed;
} Out;

static u32 Put(Out *o, const void *data, u32 n)
{
    u32 at = o->size;
    if (!Grow((void **)&o->p, &o->room, o->size + n, 1))
    {
        o->failed = true;
        return at;
    }
    if (data != NULL)
        memcpy(o->p + o->size, data, n);
    else
        memset(o->p + o->size, 0, n);
    o->size += n;
    return at;
}

static void Align(Out *o)
{
    static const u8 zeros[4];
    if (o->size % 4)
        Put(o, zeros, 4 - o->size % 4);
}

// A font into the pack (offsets from start): only the glyphs in `only` (NULL: all) keep their pictures.
static void PutFont(Out *o, u32 start, int scale, const char *only, u32 *offset, u32 *bytes)
{
    const unsigned char *alpha;
    unsigned int         alphaBytes;
    OvGlyph              glyphs[OVERLAY_GLYPHS];
    memcpy(glyphs, Draw_FontData(scale, &alpha, &alphaBytes), sizeof(glyphs));

    // Every glyph's picture on its own: glyphs can share one (Draw_FontData's), so all of them can take more
    // than alphaBytes.
    u32 all = 0, used = 0;
    for (int c = 0; c < OVERLAY_GLYPHS; c++)
    {
        OvGlyph *g = &glyphs[c];
        if (only != NULL && (c >= 95 || strchr(only, 32 + c) == NULL))      // (the first 95 are ' ' to '~')
            g->w = g->h = 0;
        all += (u32)g->w * g->h;
    }
    u8 *kept = malloc(all > 0 ? all : 1);
    if (kept == NULL || all > 0xFFFF)           // (more than a glyph's offset can reach)
    {
        free(kept);
        o->failed = true;
        return;
    }
    for (int c = 0; c < OVERLAY_GLYPHS; c++)
    {
        OvGlyph *g = &glyphs[c];
        u32 n = (u32)g->w * g->h;
        memcpy(kept + used, alpha + g->off, n);
        g->off = (u16)used;
        used += n;
    }
    Align(o);
    *offset = Put(o, glyphs, sizeof(glyphs)) - start;
    Put(o, kept, used);
    *bytes = used;
    free(kept);
}

// A pack: its header, fonts, picture table, column maps, runs, segments.
static void PutPack(Out *o, Pack *pk, bool large, OvPackPlace *place)
{
    Align(o);
    u32 start = o->size;
    OvPackHeader h;
    memset(&h, 0, sizeof(h));
    Put(o, NULL, sizeof(h));
    PutFont(o, start, 1, NULL, &h.font[OV_FONT_SMALL], &h.fontBytes[OV_FONT_SMALL]);
    if (large)
        PutFont(o, start, 2, "0123456789/", &h.font[OV_FONT_LARGE], &h.fontBytes[OV_FONT_LARGE]);
    Align(o);
    OvImage images[OV_IMAGES];
    memcpy(images, pk->images, sizeof(images));
    h.images = Put(o, NULL, sizeof(images)) - start;
    for (int i = 0; i < OV_IMAGES; i++)
        if (images[i].w > 0)
            images[i].xmap = Put(o, pk->xmaps[i], images[i].w * 2u) - start;
    if (!o->failed)
        memcpy(o->p + start + h.images, images, sizeof(images));
    Align(o);
    h.columns = Put(o, pk->columns, pk->columnCount * 2) - start;
    h.columnCount = pk->columnCount;
    Align(o);
    h.segments = Put(o, pk->segments, pk->segmentCount * SEGMENT_BYTES) - start;
    h.segmentCount = pk->segmentCount;
    if (!o->failed)
        memcpy(o->p + start, &h, sizeof(h));
    place->offset = start;
    place->size = o->size - start;
}

// The badges' ends: the columns from each side up to where the middle's repeats.
static void BadgeCaps(const Pack *pk, OverlayLayout *l)
{
    for (int s = 0; s < OV_BADGES; s++)
    {
        const OvImage *img = &pk->images[OV_IMAGE_BADGE + s];
        OvBadge *b = &l->badges[s];
        b->drawnW = BADGE_W;
        b->capLeft = b->capRight = 0;
        if (img->w == 0)
            continue;
        const u16 *xmap = pk->xmaps[OV_IMAGE_BADGE + s];
        int m = img->w / 2, left = m, right = m;
        while (left > 0 && xmap[left - 1] == xmap[m])
            left--;
        while (right < img->w - 1 && xmap[right + 1] == xmap[m])
            right++;
        b->capLeft = (u8)(left > 255 ? 255 : left);
        b->capRight = (u8)(img->w - 1 - right > 255 ? 255 : img->w - 1 - right);
    }
}

static bool UsesLarge(const OverlayLayout *l)
{
    for (int i = 0; i < 4; i++)
        if (l->list.texts[i].font == OV_FONT_LARGE || l->details.texts[i].font == OV_FONT_LARGE)
            return true;
    return false;
}

u8 *OverlayMake_Build(u32 key, u32 *size)
{
    const ThemeOverlay *ov = Theme_Overlay();
    *size = 0;
    if (ov == NULL || ov->layout == NULL || ov->draw == NULL)
        return NULL;

    OverlayLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.size = sizeof(layout);
    ov->layout(&layout);

    s_black = malloc(SHOT_BYTES);
    s_white = malloc(SHOT_BYTES);
    Pack banner, menu;
    memset(&banner, 0, sizeof(banner));
    memset(&menu, 0, sizeof(menu));
    bool ok = OvLayout_Check(&layout) && s_black != NULL && s_white != NULL && StartPack(&banner) && StartPack(&menu);

    // The prompts the screens show in a game.
    UiTab tabs[2];
    int   pressed = g_tabPressed;
    memcpy(tabs, g_tabs, sizeof(tabs));
    static const UiTab CLOSE = { KEY_B, "B", "Close" }, BACK = { KEY_B, "B", "Back" };
    g_tabPressed = -1;

    if (ok)
    {
        static const int SCREENS[][2] = { { OVERLAY_PIECE_LIST, OV_IMAGE_LIST }, { OVERLAY_PIECE_DETAILS, OV_IMAGE_DETAILS },
                                          { OVERLAY_PIECE_BLOCKED, OV_IMAGE_BLOCKED } };
        for (int i = 0; i < 3; i++)
        {
            memset(g_tabs, 0, sizeof(tabs));
            g_tabs[TAB_LEFT] = SCREENS[i][0] == OVERLAY_PIECE_DETAILS ? BACK : CLOSE;
            DrawPiece(ov, SCREENS[i][0], 0, 0, 0, 0, false);
            AddImage(&menu, SCREENS[i][1], 0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT, 0, 0, true);
        }
        memset(g_tabs, 0, sizeof(tabs));
        for (int selected = 0; selected < 2; selected++)
        {
            DrawPiece(ov, OVERLAY_PIECE_ROW, selected, 0, ROW_Y, 0, true);
            AddCovered(&menu, selected ? OV_IMAGE_ROW_SELECTED : OV_IMAGE_ROW, 0, SCREEN_HEIGHT, 0, ROW_Y);
        }
        for (int s = 0; s < OV_BADGES; s++)
        {
            DrawPiece(ov, OVERLAY_PIECE_BADGE, s, BADGE_X, BADGE_Y, BADGE_W, true);
            AddCovered(&menu, OV_IMAGE_BADGE + s, 0, SCREEN_HEIGHT, BADGE_X, BADGE_Y);
        }
        DrawPiece(ov, OVERLAY_PIECE_BANNER, 0, 0, 0, 0, true);
        bool any = false;
        for (int x = 0; x < BOTTOM_WIDTH && !any; x++)
            for (int y = 0; y < OVERLAY_BANNER_H && !any; y++)
                any = Covered(x, y);
        if (any)
            AddImage(&banner, OV_IMAGE_BANNER, 0, 0, BOTTOM_WIDTH, OVERLAY_BANNER_H, 0, 0, false);
        BadgeCaps(&menu, &layout);
        ok = !banner.failed && !menu.failed;
    }
    memcpy(g_tabs, tabs, sizeof(tabs));
    g_tabPressed = pressed;
    free(s_black);
    free(s_white);
    s_black = s_white = NULL;

    Out o = { 0 };
    if (ok)
    {
        OverlayThemeHeader h;
        memset(&h, 0, sizeof(h));
        h.magic = OVERLAY_THEME_MAGIC;
        h.format = OVERLAY_THEME_FORMAT;
        snprintf(h.theme, sizeof(h.theme), "%s", g_theme->id);
        h.key = key;
        h.layoutSize = sizeof(layout);
        Put(&o, NULL, sizeof(h));
        Put(&o, &layout, sizeof(layout));
        PutPack(&o, &banner, false, &h.banner);
        PutPack(&o, &menu, UsesLarge(&layout), &h.menu);
        if (!o.failed)
            memcpy(o.p, &h, sizeof(h));
        // Read back as the tracker will.
        OvPack check;
        ok = !o.failed && o.size <= OVERLAY_THEME_MOST && OvPack_Read(&check, o.p + h.banner.offset, h.banner.size) &&
             OvPack_Read(&check, o.p + h.menu.offset, h.menu.size);
    }
    FreePack(&banner);
    FreePack(&menu);
    if (!ok)
    {
        free(o.p);
        return NULL;
    }
    *size = o.size;
    return o.p;
}

// ---- When to make it again

static u32 Crc32(u32 crc, const void *data, u32 n)
{
    const u8 *p = data;
    crc = ~crc;
    while (n--)
    {
        crc ^= *p++;
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

// What the file is made from: its format, the theme, the app (this file's build), the add-on's file.
static u32 Key(void)
{
    static const char app[] = APP_VERSION " " __DATE__ " " __TIME__;
    u32 format = OVERLAY_THEME_FORMAT, layout = sizeof(OverlayLayout);
    u32 key = Crc32(0, &format, sizeof(format));
    key = Crc32(key, &layout, sizeof(layout));
    key = Crc32(key, g_theme->id, strlen(g_theme->id));
    key = Crc32(key, app, sizeof(app) - 1);

    char path[160];
    if (Theme_FilePath(path, sizeof(path)))
    {
        FILE *f = fopen(path, "rb");
        if (f != NULL)
        {
            u8 buffer[1024];
            size_t n;
            while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
                key = Crc32(key, buffer, (u32)n);
            fclose(f);
        }
    }
    return key;
}

void OverlayMake_Update(void)
{
    if (Theme_Overlay() == NULL)
    {
        if (remove(OVERLAY_MAKE_FILE) == 0)     // the tracker's own look
            Theme_Note("look in games: %s doesn't say how it looks there (the tracker's own)", g_theme->name);
        return;
    }

    u32 key = Key();
    OverlayThemeHeader old;
    FILE *f = fopen(OVERLAY_MAKE_FILE, "rb");
    bool same = false;
    if (f != NULL)
    {
        same = fread(&old, 1, sizeof(old), f) == sizeof(old) && old.magic == OVERLAY_THEME_MAGIC &&
               old.format == OVERLAY_THEME_FORMAT && old.key == key && strncmp(old.theme, g_theme->id, sizeof(old.theme)) == 0;
        fclose(f);
    }
    if (same)
        return;

    u32 size;
    u64 start = osGetTime();
    u8 *file = OverlayMake_Build(key, &size);
    if (file == NULL)
    {
        remove(OVERLAY_MAKE_FILE);
        Theme_Note("look in games: couldn't be made for %s (the tracker's own)", g_theme->name);
        return;
    }
    Theme_Note("look in games: made for %s in %lu ms, %lu bytes", g_theme->name, (unsigned long)(osGetTime() - start),
               (unsigned long)size);
    f = fopen(OVERLAY_MAKE_FILE ".tmp", "wb");
    bool written = f != NULL && fwrite(file, 1, size, f) == size;
    if (f != NULL)
        written = fclose(f) == 0 && written;
    free(file);
    if (written)
    {
        remove(OVERLAY_MAKE_FILE);
        written = rename(OVERLAY_MAKE_FILE ".tmp", OVERLAY_MAKE_FILE) == 0;
    }
    if (!written)
        remove(OVERLAY_MAKE_FILE ".tmp");
}
