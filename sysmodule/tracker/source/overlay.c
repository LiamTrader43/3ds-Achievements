#include "overlay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chars.h"
#include "overlay_blend.h"
#include "../../../app/source/font_inter.h"     // the app's font; only its 13 px set is used here

#pragma GCC optimize("O2")     // a banner repair races the game's next screen swap

// Luma3DS kernel extension (csvc.s).
Result svcCustomBackdoor(void *func, ...);
void   svcFlushDataCacheRange(void *address, u32 length);

// LCD registers through Luma's global physical mapping (PA | bit 31), as
// Rosalina's draw.h does. Only touched in kernel mode here. (A host test can
// define REG32 itself to render into a fake framebuffer.)
#ifndef REG32
#define REG32(pa)           (*(vu32 *)((pa) | (1u << 31)))
#endif
#define FB_BOTTOM_ADDR_1    REG32(0x10400568)
#define FB_BOTTOM_ADDR_2    REG32(0x1040056C)
#define FB_BOTTOM_FMT       REG32(0x10400570)
#define FB_BOTTOM_SEL       REG32(0x10400578)
#define FB_BOTTOM_STRIDE    REG32(0x10400590)

// Luma maps physical memory below 0x30000000 uncached at PA | bit 31 (its
// kernel extension's main.c; Flashback reads DSP memory this way), so the
// banner can be looked for in a framebuffer without cache maintenance. Slow
// per access, so only used for the per-millisecond checks.
#ifndef PA_PTR
#define PA_PTR(pa)          ((u8 *)((pa) | (1u << 31)))
#endif

#define SCREEN_WIDTH        320
#define SCREEN_HEIGHT       240
#define BANNER_HEIGHT       30
#define BACKGROUND_ALPHA    166     // out of 256: background over the game (~65%)
#define BANNER_TITLE_Y      3       // tops of the banner's two lines of text
#define BANNER_TEXT_Y       15
#define BANNER_GAP          6       // between the second line and its right-aligned text
#define NO_SENTINEL         0xFF    // a column of a look's banner that shows nothing

_Static_assert(OVERLAY_LINE_H == 13, "overlay.h line height = the font13 set");
_Static_assert(BANNER_TEXT_Y + FONT13_BOTTOM < BANNER_HEIGHT - 1, "text stays above the gold bottom edge");
_Static_assert(SCREEN_WIDTH - 16 == OVERLAY_BANNER_W, "overlay.h banner width");
_Static_assert(BANNER_HEIGHT == OVERLAY_BANNER_H, "a look's banner is as tall as the tracker's own");
_Static_assert(sizeof(OvGlyph) == sizeof(FontGlyph), "a look's glyphs are font_inter.h's");
_Static_assert(sizeof(font13_glyphs) / sizeof(font13_glyphs[0]) == CHARS_GLYPHS, "font_inter.h has chars.h's characters");

static const Rgb BACKGROUND = { 16, 16, 24 };
static const Rgb GOLD = { 255, 196, 40 };
static const Rgb TEXT = { 255, 255, 255 };

#define MAX_BUFFERS         6       // bottom buffers a game rotates through (SM3DL: 3)
#define BUFFER_MEMORY_MS    500     // a buffer not shown for this long is forgotten
#define BANNER_PRIORITY     0x20    // while a banner is up (the tracker's own is 58)

// ---- Faces and the theme's look

typedef struct
{
    const FontGlyph *glyphs;    // CHARS_GLYPHS of them (chars.h)
    const u8        *alpha;
    int              minX, maxRight;    // leftmost and past the rightmost picture column, from the pen
} Face;

static const Face   INTER = { font13_glyphs, font13_alpha, FONT13_MIN_X, FONT13_MAX_RIGHT };
static Face         s_faces[OV_FONTS] = { { font13_glyphs, font13_alpha, FONT13_MIN_X, FONT13_MAX_RIGHT },
                                          { font13_glyphs, font13_alpha, FONT13_MIN_X, FONT13_MAX_RIGHT } };
static const OvPack        *s_pack;     // the look's pictures (NULL: none)
static const OverlayLayout *s_layout;

void Overlay_SetLook(const OvPack *pack, const OverlayLayout *layout)
{
    s_pack = pack;
    s_layout = pack != NULL ? layout : NULL;
    for (int f = 0; f < OV_FONTS; f++)
    {
        int from = pack != NULL && pack->glyphs[f] == NULL ? OV_FONT_SMALL : f;    // no large one: the small
        if (pack != NULL && pack->glyphs[from] != NULL)
            s_faces[f] = (Face){ (const FontGlyph *)pack->glyphs[from], pack->alpha[from], pack->minX[from],
                                 pack->maxRight[from] };
        else
            s_faces[f] = INTER;
    }
}

static inline const FontGlyph *GlyphIn(int font, char ch)
{
    return &s_faces[font].glyphs[Chars_Glyph((unsigned char)ch)];
}

static inline const FontGlyph *Glyph(char ch)
{
    return GlyphIn(OV_FONT_SMALL, ch);
}

// Whether the look has its own banner: a picture exactly across the banner's rows.
static bool LookBanner(void)
{
    if (s_layout == NULL || !OvPack_Has(s_pack, OV_IMAGE_BANNER))
        return false;
    const OvImage *img = &s_pack->images[OV_IMAGE_BANNER];
    return img->w == SCREEN_WIDTH && img->h == BANNER_HEIGHT && img->ox == 0 && img->oy == 0;
}

int Overlay_BannerWidth(void)
{
    return LookBanner() ? s_layout->banner.right - s_layout->banner.textX : OVERLAY_BANNER_W;
}

typedef struct
{
    const char *title;
    const char *text;
    const char *rightText;  // right-aligned on the text line (e.g. "1/3")
    int         rightX;     // where rightText starts
    u32         kernPaToVa;
    u32         pa;         // probe: out, the on-screen buffer; draw: in (buffer that was flushed)
    u32         shown;      // probe: out, the on-screen buffer (kept while pa is reused)
    u32         fmt, stride;    // probe: out
    u32         size;       // probe: out, bytes a buffer spans
    u32         registers[2];   // probe: out, the two address registers
    u32         buffers[MAX_BUFFERS];   // probe: in, buffers the game has shown lately
    u32         count;
    bool        missing[MAX_BUFFERS];   // probe: out, the banner is (partly) gone from that buffer
    bool        drew;       // draw: out
    // A look's banner (LookBanner): where each column's own pixel is checked, and what was written there
    // in each buffer.
    bool        look;
    const u8   *sentinel;   // per column: its row (NO_SENTINEL: nothing there)
    u32       (*expected)[SCREEN_WIDTH];    // per buffer (in buffers' order)
    bool       *valid;      // per buffer: expected holds what was last written
    u32         index;      // draw: in, which buffer pa is
} DrawArgs;

static const u8 BYTES_PER_PIXEL[8] = { 4, 3, 2, 2, 2, 0, 0, 0 };

static void Encode(u32 fmt, Rgb c, u8 *out)
{
    switch (fmt)
    {
        case GSP_RGBA8_OES:     // bytes: A, B, G, R
            out[0] = 0xFF; out[1] = c.b; out[2] = c.g; out[3] = c.r;
            break;
        case GSP_BGR8_OES:      // bytes: B, G, R
            out[0] = c.b; out[1] = c.g; out[2] = c.r;
            break;
        case GSP_RGB565_OES:
            *(u16 *)out = (u16)(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
            break;
        case GSP_RGB5_A1_OES:
            *(u16 *)out = (u16)(((c.r >> 3) << 11) | ((c.g >> 3) << 6) | ((c.b >> 3) << 1) | 1);
            break;
        case GSP_RGBA4_OES:
            *(u16 *)out = (u16)(((c.r >> 4) << 12) | ((c.g >> 4) << 8) | ((c.b >> 4) << 4) | 0xF);
            break;
    }
}

static Rgb Decode(u32 fmt, const u8 *p)
{
    u32 v;
    switch (fmt)
    {
        case GSP_RGBA8_OES:
            return (Rgb){ p[3], p[2], p[1] };
        case GSP_BGR8_OES:
            return (Rgb){ p[2], p[1], p[0] };
        case GSP_RGB565_OES:
            v = *(const u16 *)p;
            return (Rgb){ (u8)(((v >> 11) & 31) << 3), (u8)(((v >> 5) & 63) << 2), (u8)((v & 31) << 3) };
        case GSP_RGB5_A1_OES:
            v = *(const u16 *)p;
            return (Rgb){ (u8)(((v >> 11) & 31) << 3), (u8)(((v >> 6) & 31) << 3), (u8)(((v >> 1) & 31) << 3) };
        default:    // GSP_RGBA4_OES
            v = *(const u16 *)p;
            return (Rgb){ (u8)(((v >> 12) & 15) << 4), (u8)(((v >> 8) & 15) << 4), (u8)(((v >> 4) & 15) << 4) };
    }
}

// A look's pixel (r g b t, overlay_theme.h) over under: rgb + under * t / 255, worked out as a share of 256
// (t + t / 128: 255 -> 256), so a multiply and a shift (a banner repair races the game's next frame). The
// app keeps each colour low enough that this stays under 256 (overlay_make.c); a damaged file only gets
// wrong colours.
static inline u32 Share(u32 t)
{
    return t + (t >> 7);
}

static inline u8 OverByte(u32 under, u32 c, u32 share)
{
    return (u8)(c + ((under * share) >> 8));
}

static inline Rgb Over(Rgb under, const u8 *px)
{
    u32 t = px[3];
    if (t == 0)
        return (Rgb){ px[0], px[1], px[2] };
    if (t == 255)
        return under;
    u32 k = Share(t);
    return (Rgb){ OverByte(under.r, px[0], k), OverByte(under.g, px[1], k), OverByte(under.b, px[2], k) };
}

// Framebuffers are stored rotated: screen column x is 240 pixels at
// pa + x * stride, and offset y * bpp is screen row 239 - y.
static inline u8 *Pixel(u8 *fb, u32 stride, u32 bpp, u32 x, u32 y)
{
    return fb + x * stride + (SCREEN_HEIGHT - 1 - y) * bpp;
}

// The pen moves in 1/64 pixels; a position is rounded to the nearest pixel.
static inline int Pixels(int pen64)
{
    return (pen64 + 32) >> 6;
}

int Overlay_TextWidthIn(int font, const char *text)
{
    int pen64 = 0;
    for (; *text != '\0'; text++)
        pen64 += GlyphIn(font, *text)->adv64;
    return Pixels(pen64);
}

int Overlay_TextWidth(const char *text)
{
    return Overlay_TextWidthIn(OV_FONT_SMALL, text);
}

int Overlay_TextFitIn(int font, const char *text, int width)
{
    int pen64 = 0, n = 0;
    for (; text[n] != '\0'; n++)
    {
        pen64 += GlyphIn(font, text[n])->adv64;
        if (Pixels(pen64) > width)
            break;
    }
    return n;
}

int Overlay_TextFit(const char *text, int width)
{
    return Overlay_TextFitIn(OV_FONT_SMALL, text, width);
}

void Overlay_EllipsizeIn(int font, char *out, u32 capacity, const char *text, int maxWidth)
{
    u32 length = strlen(text);
    if (length < capacity && Overlay_TextWidthIn(font, text) <= maxWidth)
    {
        memcpy(out, text, length + 1);
        return;
    }
    int keep = Overlay_TextFitIn(font, text, maxWidth - Overlay_TextWidthIn(font, "..."));
    if (keep > (int)capacity - 4)
        keep = (int)capacity - 4;
    if (keep < 0)
        keep = 0;
    while (keep > 0 && text[keep - 1] == ' ')
        keep--;                     // no gap before the dots
    memcpy(out, text, keep);
    memcpy(out + keep, "...", 4);
}

void Overlay_Ellipsize(char *out, u32 capacity, const char *text, int maxWidth)
{
    Overlay_EllipsizeIn(OV_FONT_SMALL, out, capacity, text, maxWidth);
}

// How much of a pixel a glyph covers, from its image (0-255) to 16 steps like the app's text.
static inline u32 Cover(u32 alpha)
{
    return (alpha * 16 + 127) / 255;
}

// c over `under` by cover (0-16).
static inline Rgb Mix(Rgb under, Rgb c, u32 cover)
{
    if (cover >= 16)
        return c;
    return (Rgb){ (u8)((under.r * (16 - cover) + c.r * cover) / 16), (u8)((under.g * (16 - cover) + c.g * cover) / 16),
                  (u8)((under.b * (16 - cover) + c.b * cover) / 16) };
}

static inline u8 MixByte(u32 under, u32 c, u32 cover)
{
    return (u8)((under * (16 - cover) + c * cover) / 16);
}

// The text colour c over the framebuffer pixel at p by cover (1-16): the same result as
// Encode(Mix(Decode(p))), but the common formats are blended in place. Measured on an Old
// 3DS, the general way cost ~2.9 ms per banner repair in OoT (about 2,200 text pixels).
static inline void BlendTextPixel(u8 *p, u32 fmt, Rgb c, u32 cover)
{
    if (cover >= 16)
        cover = 16;
    switch (fmt)
    {
        case GSP_BGR8_OES:      // bytes: B, G, R
            p[0] = MixByte(p[0], c.b, cover);
            p[1] = MixByte(p[1], c.g, cover);
            p[2] = MixByte(p[2], c.r, cover);
            return;
        case GSP_RGBA8_OES:     // bytes: A, B, G, R
            p[0] = 0xFF;
            p[1] = MixByte(p[1], c.b, cover);
            p[2] = MixByte(p[2], c.g, cover);
            p[3] = MixByte(p[3], c.r, cover);
            return;
        case GSP_RGB565_OES:    // channels widened as Decode does, mixed, narrowed as Encode does
        {
            u32 v = *(u16 *)p;
            u32 r = MixByte(((v >> 11) & 31) << 3, c.r, cover);
            u32 g = MixByte(((v >> 5) & 63) << 2, c.g, cover);
            u32 b = MixByte((v & 31) << 3, c.b, cover);
            *(u16 *)p = (u16)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            return;
        }
        default:
        {
            u8 raw[4];
            Encode(fmt, Mix(Decode(fmt, p), c, cover), raw);
            memcpy(p, raw, BYTES_PER_PIXEL[fmt & 7]);
            return;
        }
    }
}

// Draws s from x, blended over what's there, stopping before any character would
// pass `limit`, only in the screen columns marked in `columns`.
static void DrawText(u8 *fb, u32 stride, u32 bpp, u32 fmt, int x, int y, int limit, const char *s, Rgb c,
                     const bool *columns)
{
    int pen64 = x << 6;
    const u8 *glyphAlpha = s_faces[OV_FONT_SMALL].alpha;

    for (; *s != '\0'; s++)
    {
        const FontGlyph *g = Glyph(*s);
        if (Pixels(pen64 + g->adv64) > limit)
            break;
        int left = Pixels(pen64) + g->x;
        for (int col = 0; col < g->w; col++)
        {
            int px = left + col;
            if (px < 0 || px >= SCREEN_WIDTH || !columns[px])
                continue;
            const u8 *alpha = glyphAlpha + g->off + col;
            for (int row = 0; row < g->h; row++, alpha += g->w)
            {
                int py = y + g->y + row;
                u32 cover = Cover(*alpha);
                if (cover != 0 && py >= 0 && py < SCREEN_HEIGHT)    // 0 would leave the pixel as it is
                    BlendTextPixel(Pixel(fb, stride, bpp, px, py), fmt, c, cover);
            }
        }
        pen64 += g->adv64;
    }
}

// The bottom screen's on-screen buffer, or 0. Kernel mode.
static u32 CurrentBuffer(u32 *fmt, u32 *bpp, u32 *stride)
{
    *fmt = FB_BOTTOM_FMT & 7;
    *bpp = BYTES_PER_PIXEL[*fmt];
    *stride = FB_BOTTOM_STRIDE;
    u32 pa = (FB_BOTTOM_SEL & 1) ? FB_BOTTOM_ADDR_2 : FB_BOTTOM_ADDR_1;
    return (*bpp == 0 || *stride < SCREEN_HEIGHT * *bpp) ? 0 : pa;
}

// Physical memory a framebuffer can be in (VRAM or FCRAM). The address
// registers can hold anything before a game sets them.
static bool IsFramebuffer(u32 pa, u32 size)
{
    return (pa >= 0x18000000 && pa + size <= 0x18600000) || (pa >= 0x20000000 && pa + size <= 0x30000000);
}

// A pixel's bytes as a number, to compare.
static inline u32 Raw(const u8 *p, u32 bpp)
{
    u32 v = 0;
    memcpy(&v, p, bpp);
    return v;
}

// Kernel mode: which buffer is on screen, the address registers, and whether
// the banner's gold bottom edge is intact in each buffer the game has shown
// lately (read uncached, so a frame the GPU just wrote is seen without
// flushing). A look's banner: whether each column still has what was written in it.
static void ProbeKernel(DrawArgs *a)
{
    u32 fmt, bpp, stride;
    a->pa = a->shown = CurrentBuffer(&fmt, &bpp, &stride);
    a->size = SCREEN_WIDTH * stride;
    a->fmt = fmt;
    a->stride = stride;
    a->registers[0] = FB_BOTTOM_ADDR_1;
    a->registers[1] = FB_BOTTOM_ADDR_2;

    u8 gold[4];
    Encode(fmt, GOLD, gold);
    for (u32 i = 0; i < a->count; i++)
    {
        u32 pa = a->buffers[i];
        // Every 4th column and the last: a new frame replaces them all, and
        // DrawKernel then checks every column.
        a->missing[i] = false;
        if (a->shown == 0 || !IsFramebuffer(pa, a->size))
            continue;
        if (a->look && !a->valid[i])
        {
            a->missing[i] = true;           // nothing written in it yet
            continue;
        }
        for (u32 x = 0; x < SCREEN_WIDTH && !a->missing[i]; x = x + 4 < SCREEN_WIDTH ? x + 4 : (x == SCREEN_WIDTH - 1 ? SCREEN_WIDTH : SCREEN_WIDTH - 1))
        {
            if (!a->look)
                a->missing[i] = memcmp(Pixel(PA_PTR(pa), stride, bpp, x, BANNER_HEIGHT - 1), gold, bpp) != 0;
            else if (a->sentinel[x] != NO_SENTINEL)
                a->missing[i] = Raw(Pixel(PA_PTR(pa), stride, bpp, x, a->sentinel[x]), bpp) != a->expected[i][x];
        }
    }
}

// A look's banner: each column's run of segment numbers (worked out before a banner, not per pixel).
static const u16 *s_bannerRun[SCREEN_WIDTH];

// A look's pixels px (r g b t) over n pixels of a 16-bit screen going up from p: the same values as
// Encode(Over(Decode)), with the format fixed in each call so the compiler makes a loop for each (no
// calls or switches per pixel: SM3DL and NSMB2 use RGB565).
static inline __attribute__((always_inline)) void LookSegment16(u8 *p, const u8 *px, u32 n, u32 fmt)
{
    for (u32 j = 0; j < n; j++, px += 4, p -= 2)
    {
        u32 t = px[3];
        if (t == 255)
            continue;
        u32 r = px[0], g = px[1], b = px[2];
        if (t != 0)
        {
            u32 v = *(const u16 *)p, k = Share(t);
            if (fmt == GSP_RGB565_OES)
                r = OverByte(((v >> 11) & 31) << 3, r, k), g = OverByte(((v >> 5) & 63) << 2, g, k),
                b = OverByte((v & 31) << 3, b, k);
            else if (fmt == GSP_RGB5_A1_OES)
                r = OverByte(((v >> 11) & 31) << 3, r, k), g = OverByte(((v >> 6) & 31) << 3, g, k),
                b = OverByte(((v >> 1) & 31) << 3, b, k);
            else
                r = OverByte(((v >> 12) & 15) << 4, r, k), g = OverByte(((v >> 8) & 15) << 4, g, k),
                b = OverByte(((v >> 4) & 15) << 4, b, k);
        }
        if (fmt == GSP_RGB565_OES)
            *(u16 *)p = (u16)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        else if (fmt == GSP_RGB5_A1_OES)
            *(u16 *)p = (u16)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1);
        else
            *(u16 *)p = (u16)(((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) | 0xF);
    }
}

// Kernel mode: a look's banner into buffer a->pa: every column whose own pixel isn't what was
// written there (or every one, the first time) is blended again over the game, then its text.
static void DrawLookKernel(DrawArgs *a, u8 *fb, u32 fmt, u32 bpp, u32 stride)
{
    static bool redraw[SCREEN_WIDTH];
    const OvBanner *b = &s_layout->banner;
    const u8       *segments = s_pack->segments;
    const u32       rows = s_pack->images[OV_IMAGE_BANNER].h;
    const u32      *expected = a->expected[a->index];
    bool            first = !a->valid[a->index], any = false;

    for (u32 x = 0; x < SCREEN_WIDTH; x++)
    {
        redraw[x] = a->sentinel[x] != NO_SENTINEL && (first || Raw(Pixel(fb, stride, bpp, x, a->sentinel[x]), bpp) != expected[x]);
        any |= redraw[x];
    }
    if (!any)
        return;

    for (u32 x = 0; x < SCREEN_WIDTH; x++)
    {
        if (!redraw[x])
            continue;
        const u16 *run = s_bannerRun[x];
        u8        *p = Pixel(fb, stride, bpp, x, 0);
        for (u32 y0 = 0; y0 < rows; y0 += OVERLAY_SEGMENT_ROWS)
        {
            const u8 *px = segments + (u32)run[y0 / OVERLAY_SEGMENT_ROWS] * OVERLAY_SEGMENT_ROWS * 4;
            u32       n = rows - y0 < OVERLAY_SEGMENT_ROWS ? rows - y0 : OVERLAY_SEGMENT_ROWS;
            if (fmt == GSP_BGR8_OES)
                for (u32 j = 0; j < n; j++, px += 4, p -= 3)
                {
                    u32 t = px[3];
                    if (t == 0)
                        p[0] = px[2], p[1] = px[1], p[2] = px[0];
                    else if (t != 255)
                    {
                        u32 k = Share(t);
                        p[0] = OverByte(p[0], px[2], k);
                        p[1] = OverByte(p[1], px[1], k);
                        p[2] = OverByte(p[2], px[0], k);
                    }
                }
            else if (fmt == GSP_RGB565_OES)
                LookSegment16(p, px, n, GSP_RGB565_OES), p -= 2 * n;
            else if (fmt == GSP_RGBA8_OES)
                for (u32 j = 0; j < n; j++, px += 4, p -= 4)
                {
                    u32 t = px[3];
                    if (t == 255)
                        continue;
                    u32 k = Share(t);
                    p[0] = 0xFF;
                    p[1] = t == 0 ? px[2] : OverByte(p[1], px[2], k);
                    p[2] = t == 0 ? px[1] : OverByte(p[2], px[1], k);
                    p[3] = t == 0 ? px[0] : OverByte(p[3], px[0], k);
                }
            else if (fmt == GSP_RGB5_A1_OES)
                LookSegment16(p, px, n, GSP_RGB5_A1_OES), p -= 2 * n;
            else
                LookSegment16(p, px, n, GSP_RGBA4_OES), p -= 2 * n;
        }
    }

    Rgb title = { b->title.r, b->title.g, b->title.b }, text = { b->text.r, b->text.g, b->text.b };
    Rgb right = { b->rightText.r, b->rightText.g, b->rightText.b };
    DrawText(fb, stride, bpp, fmt, b->titleX, b->titleY, b->right, a->title, title, redraw);
    DrawText(fb, stride, bpp, fmt, b->textX, b->textY, a->rightText[0] != '\0' ? a->rightX - b->gap : b->right,
             a->text, text, redraw);
    DrawText(fb, stride, bpp, fmt, a->rightX, b->textY, SCREEN_WIDTH, a->rightText, right, redraw);

    for (u32 x = 0; x < SCREEN_WIDTH; x++)
        if (redraw[x])
            a->expected[a->index][x] = Raw(Pixel(fb, stride, bpp, x, a->sentinel[x]), bpp);
    a->valid[a->index] = true;
    a->drew = true;
}

// Kernel mode: draws the banner into buffer a->pa (if the screen's format
// hasn't changed since the probe). Column by column: a screen column is stored contiguously,
// and the game's next frame can land on only some of them, so each column
// whose gold pixel (on the banner's bottom edge) is gone is redrawn and the
// others are left alone (blending twice would darken them).
static void DrawKernel(DrawArgs *a)
{
    static bool redraw[SCREEN_WIDTH];
    u32         fmt, bpp, stride;

    a->drew = false;
    if (CurrentBuffer(&fmt, &bpp, &stride) == 0 || fmt != a->fmt || stride != a->stride
        || !IsFramebuffer(a->pa, SCREEN_WIDTH * stride))
        return;

    u8 *fb = (u8 *)(a->pa + a->kernPaToVa);
    if (a->look)
    {
        DrawLookKernel(a, fb, fmt, bpp, stride);
        return;
    }

    u8 gold[4];
    Encode(fmt, GOLD, gold);
    bool any = false;
    for (u32 x = 0; x < SCREEN_WIDTH; x++)
    {
        redraw[x] = memcmp(Pixel(fb, stride, bpp, x, BANNER_HEIGHT - 1), gold, bpp) != 0;
        any |= redraw[x];
    }
    if (!any)
        return;

    for (u32 x = 0; x < SCREEN_WIDTH; x++)
    {
        if (!redraw[x])
            continue;
        if (Blend_Column(Pixel(fb, stride, bpp, x, 0), fmt, BANNER_HEIGHT - 1,
                         (BlendColor){ BACKGROUND.r, BACKGROUND.g, BACKGROUND.b }, BACKGROUND_ALPHA))
        {
            memcpy(Pixel(fb, stride, bpp, x, BANNER_HEIGHT - 1), gold, bpp);
            continue;
        }

        for (u32 y = 0; y < BANNER_HEIGHT - 1; y++)
        {
            u8 *p = Pixel(fb, stride, bpp, x, y);
            Rgb under = Decode(fmt, p);
            Rgb mixed = {
                (u8)((BACKGROUND.r * BACKGROUND_ALPHA + under.r * (256 - BACKGROUND_ALPHA)) >> 8),
                (u8)((BACKGROUND.g * BACKGROUND_ALPHA + under.g * (256 - BACKGROUND_ALPHA)) >> 8),
                (u8)((BACKGROUND.b * BACKGROUND_ALPHA + under.b * (256 - BACKGROUND_ALPHA)) >> 8),
            };
            u8 raw[4];
            Encode(fmt, mixed, raw);
            memcpy(p, raw, bpp);
        }
        memcpy(Pixel(fb, stride, bpp, x, BANNER_HEIGHT - 1), gold, bpp);
    }

    // Each text pixel is blended over the background just drawn in its column.
    DrawText(fb, stride, bpp, fmt, 8, BANNER_TITLE_Y, SCREEN_WIDTH - 8, a->title, GOLD, redraw);
    DrawText(fb, stride, bpp, fmt, 8, BANNER_TEXT_Y, a->rightX - BANNER_GAP, a->text, TEXT, redraw);
    DrawText(fb, stride, bpp, fmt, a->rightX, BANNER_TEXT_Y, SCREEN_WIDTH - 8, a->rightText, TEXT, redraw);
    a->drew = true;
}

// Kernel virtual address of physical memory (as Flashback's KERNPA2VA_OFFSET).
static u32 KernPaToVa(void)
{
    return GET_VERSION_MINOR(osGetKernelVersion()) < 44 ? 0xD0000000 : 0xC0000000;
}

// The game draws each new frame into a buffer that isn't on screen, then
// shows it. The banner has to be back in that buffer before then, or the
// frame is seen without it. Games rotate through more buffers than the two
// address registers hold (SM3DL uses three: the next frame goes into the one
// in neither register), so every buffer shown in the last BUFFER_MEMORY_MS
// is watched. Logged on hardware before this: SM3DL swapped 134 times in 5 s
// and the banner was restored in time only twice.
static struct
{
    u32 pa;
    u64 lastSeen;
} g_known[MAX_BUFFERS];
static u32 g_knownCount, g_knownFmt, g_knownStride;

// A look's banner: what was last written in each column's own pixel, per buffer (g_known's order).
static u32  g_expected[MAX_BUFFERS][SCREEN_WIDTH];
static bool g_expectedValid[MAX_BUFFERS];
static u8   g_sentinel[SCREEN_WIDTH];

// What the last banner saw, for the log (Overlay_Stats).
static struct
{
    u32 ticks, maxGapUs, maxTickUs;
    u32 swaps;              // on-screen buffer changes
    u32 fixedShown;         // banner restored in the on-screen buffer (late: seen without it)
    u32 fixedRegister;      // ... in the other register's buffer
    u32 fixedOther;         // ... in a buffer in neither register (the next frame)
    u32 seen[4], seenCount; // distinct buffer addresses in the registers
    u32 fmt, stride;
    s32 priorityResult;
    u32 fixes;              // repairs timed below
    u32 flushBeforeUs, flushBeforeMaxUs, drawUs, drawMaxUs, flushAfterUs, flushAfterMaxUs;
    u32 swappedDuringFix;   // the buffer being repaired went on screen before the repair ended
    bool look;              // the theme's look
} g_stats;

// Adds one timed step to a running total and maximum.
static void AddTiming(u64 from, u64 to, u32 *total, u32 *maximum)
{
    u32 us = (u32)((to - from) / CPU_TICKS_PER_USEC);
    *total += us;
    if (us > *maximum)
        *maximum = us;
}

// Kernel mode: just the on-screen buffer.
static void ShownKernel(DrawArgs *a)
{
    u32 fmt, bpp, stride;
    a->shown = CurrentBuffer(&fmt, &bpp, &stride);
}

static void NoteSeen(u32 pa)
{
    for (u32 i = 0; i < g_stats.seenCount && i < 4; i++)
        if (g_stats.seen[i] == pa)
            return;
    if (g_stats.seenCount < 4)
        g_stats.seen[g_stats.seenCount] = pa;
    g_stats.seenCount++;
}

// Adds the buffers in the address registers to g_known (or refreshes them)
// and forgets buffers not shown lately.
static void RememberBuffers(const DrawArgs *a)
{
    u64 now = osGetTime();
    if (a->fmt != g_knownFmt || a->stride != g_knownStride)
        g_knownCount = 0;
    g_knownFmt = a->fmt;
    g_knownStride = a->stride;

    for (u32 r = 0; r < 2 && a->shown != 0; r++)
    {
        u32 pa = a->registers[r];
        if (!IsFramebuffer(pa, a->size))
            continue;
        NoteSeen(pa);
        u32 i = 0;
        while (i < g_knownCount && g_known[i].pa != pa)
            i++;
        if (i == g_knownCount)
        {
            if (g_knownCount < MAX_BUFFERS)
                g_knownCount++;
            else                                // replace the one shown longest ago
            {
                i = 0;
                for (u32 j = 1; j < MAX_BUFFERS; j++)
                    if (g_known[j].lastSeen < g_known[i].lastSeen)
                        i = j;
            }
            g_known[i].pa = pa;
            g_expectedValid[i] = false;
        }
        g_known[i].lastSeen = now;
    }

    for (u32 i = 0; i < g_knownCount; )
        if (now - g_known[i].lastSeen > BUFFER_MEMORY_MS)
        {
            g_knownCount--;
            g_known[i] = g_known[g_knownCount];
            memcpy(g_expected[i], g_expected[g_knownCount], sizeof(g_expected[i]));
            g_expectedValid[i] = g_expectedValid[g_knownCount];
        }
        else
            i++;
}

static void OverlayTick(DrawArgs *args)
{
    args->count = g_knownCount;
    for (u32 i = 0; i < g_knownCount; i++)
        args->buffers[i] = g_known[i].pa;

    svcCustomBackdoor(ProbeKernel, args);
    u32 shown = args->shown;
    for (u32 i = 0; i < args->count; i++)
    {
        if (!args->missing[i])
            continue;
        // Drop stale cache lines first: the GPU writes frames behind the
        // cache, and the banner blends with what's really there.
        args->pa = args->buffers[i];
        args->index = i;
        u64 t0 = svcGetSystemTick();
        svcFlushDataCacheRange((void *)(args->pa + args->kernPaToVa), args->size);
        u64 t1 = svcGetSystemTick();
        svcCustomBackdoor(DrawKernel, args);
        u64 t2 = svcGetSystemTick();
        if (!args->drew)
            continue;
        svcFlushDataCacheRange((void *)(args->pa + args->kernPaToVa), args->size);  // let the LCD see it
        u64 t3 = svcGetSystemTick();

        g_stats.fixes++;
        AddTiming(t0, t1, &g_stats.flushBeforeUs, &g_stats.flushBeforeMaxUs);
        AddTiming(t1, t2, &g_stats.drawUs, &g_stats.drawMaxUs);
        AddTiming(t2, t3, &g_stats.flushAfterUs, &g_stats.flushAfterMaxUs);
        svcCustomBackdoor(ShownKernel, args);
        if (args->pa != shown && args->shown == args->pa)
            g_stats.swappedDuringFix++;
        args->shown = shown;

        if (args->pa == shown)
            g_stats.fixedShown++;
        else if (args->pa == args->registers[0] || args->pa == args->registers[1])
            g_stats.fixedRegister++;
        else
            g_stats.fixedOther++;
    }
    RememberBuffers(args);      // a buffer new to the registers is checked next tick
}

// A look's banner: the row of each column checked to see whether the banner is still there, the
// most solid one (lowest down of those): a column that shows nothing has none.
static void FindSentinels(void)
{
    const OvImage  *img = &s_pack->images[OV_IMAGE_BANNER];
    const uint16_t *xmap = (const uint16_t *)(s_pack->bytes + img->xmap);
    for (int x = 0; x < SCREEN_WIDTH; x++)
    {
        s_bannerRun[x] = s_pack->columns + xmap[x < img->w ? x : img->w - 1];
        int best = NO_SENTINEL, bestT = 255;
        for (int y = 0; x < img->w && y < img->h && y < BANNER_HEIGHT; y++)
        {
            int t = OvPack_Pixel(s_pack, img, x, y)[3];
            if (t <= bestT && t < 255)
                best = y, bestT = t;
        }
        g_sentinel[x] = (u8)best;
    }
}

// Overlay_AtMoment's, and the banner being shown while it's called (Overlay_Tick).
static struct
{
    u32   ms;
    void (*fn)(void *);
    void *arg;
} s_moment;
static DrawArgs *s_showing;

void Overlay_AtMoment(u32 milliseconds, void (*fn)(void *), void *arg)
{
    s_moment.ms = milliseconds;
    s_moment.fn = fn;
    s_moment.arg = arg;
}

void Overlay_Tick(void)
{
    if (s_showing != NULL)
        OverlayTick(s_showing);
}

void Overlay_Show(const char *title, const char *text, const char *rightText, u32 milliseconds)
{
    static char fittedTitle[64], fittedText[128];
    bool look = LookBanner();
    int  right = look ? s_layout->banner.right : SCREEN_WIDTH - 8;
    int  titleX = look ? s_layout->banner.titleX : 8, textX = look ? s_layout->banner.textX : 8;
    int  gap = look ? s_layout->banner.gap : BANNER_GAP;
    int  rightX = right - Overlay_TextWidth(rightText);

    // Measured here, before the kernel-mode drawing.
    Overlay_Ellipsize(fittedTitle, sizeof(fittedTitle), title, look ? right - titleX : OVERLAY_BANNER_W);
    Overlay_Ellipsize(fittedText, sizeof(fittedText), text, (rightText[0] != '\0' ? rightX - gap : right) - textX);

    DrawArgs args = { .title = fittedTitle, .text = fittedText, .rightText = rightText, .rightX = rightX,
                      .kernPaToVa = KernPaToVa(), .look = look, .sentinel = g_sentinel, .expected = g_expected,
                      .valid = g_expectedValid };
    u32      lastShown = 0;
    u64      last = 0;
    s32      priority = 0;

    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.look = look;
    g_knownCount = 0;
    memset(g_expectedValid, 0, sizeof(g_expectedValid));
    if (look)
        FindSentinels();

    // At its own low priority the tracker was kept waiting up to 65 ms on
    // hardware, missing frames entirely. The loop mostly sleeps, so a higher
    // priority is cheap.
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    g_stats.priorityResult = svcSetThreadPriority(CUR_THREAD_HANDLE, BANNER_PRIORITY);

    u64 begin = osGetTime();
    for (u64 end = begin + milliseconds; osGetTime() < end; )
    {
        u64 start = svcGetSystemTick();
        if (last != 0 && (u32)((start - last) / CPU_TICKS_PER_USEC) > g_stats.maxGapUs)
            g_stats.maxGapUs = (u32)((start - last) / CPU_TICKS_PER_USEC);
        last = start;

        OverlayTick(&args);

        u32 tickUs = (u32)((svcGetSystemTick() - start) / CPU_TICKS_PER_USEC);
        if (tickUs > g_stats.maxTickUs)
            g_stats.maxTickUs = tickUs;
        if (lastShown != 0 && args.shown != lastShown)
            g_stats.swaps++;
        lastShown = args.shown;
        g_stats.fmt = args.fmt;
        g_stats.stride = args.stride;
        g_stats.ticks++;

        if (s_moment.fn != NULL && osGetTime() - begin >= s_moment.ms)
        {
            void (*fn)(void *) = s_moment.fn;
            u64 from = osGetTime();
            s_moment.fn = NULL;
            s_showing = &args;
            fn(s_moment.arg);
            s_showing = NULL;
            end += osGetTime() - from;  // the banner's time with the game going on
            last = 0;                   // (no gap between checks)
        }

        svcSleepThread(250 * 1000LL);
    }
    s_moment.fn = NULL;

    if (R_SUCCEEDED(g_stats.priorityResult))
        svcSetThreadPriority(CUR_THREAD_HANDLE, priority);
}

void Overlay_Stats(char *out, u32 size)
{
    snprintf(out, size, "%sticks %lu, max gap %lu us, max tick %lu us, swaps %lu, fixed shown %lu, "
             "fixed other register %lu, fixed unlisted %lu, buffers %lu (%08lX %08lX %08lX %08lX), "
             "fmt %lu, stride %lu, priority %08lX, fixes %lu, us avg/max flush %lu/%lu draw %lu/%lu flush %lu/%lu, swapped during fix %lu",
             g_stats.look ? "theme's look, " : "", g_stats.ticks, g_stats.maxGapUs, g_stats.maxTickUs, g_stats.swaps,
             g_stats.fixedShown, g_stats.fixedRegister, g_stats.fixedOther, g_stats.seenCount, g_stats.seen[0],
             g_stats.seen[1], g_stats.seen[2], g_stats.seen[3], g_stats.fmt, g_stats.stride, (u32)g_stats.priorityResult,
             g_stats.fixes, g_stats.flushBeforeUs / (g_stats.fixes ? g_stats.fixes : 1), g_stats.flushBeforeMaxUs,
             g_stats.drawUs / (g_stats.fixes ? g_stats.fixes : 1), g_stats.drawMaxUs,
             g_stats.flushAfterUs / (g_stats.fixes ? g_stats.fixes : 1), g_stats.flushAfterMaxUs, g_stats.swappedDuringFix);
}

u32 Overlay_Buffer(void)
{
    DrawArgs args = { 0 };
    svcCustomBackdoor(ProbeKernel, &args);
    return args.pa;
}

// ---- The whole screen (the menu): made a column at a time, only in the rows that changed

// A screen column while it's made: r | g << 8 | b << 16 per pixel (a look's pixels' byte order), so
// two channels go through each multiply.
typedef u32 Px;

static inline Px Pack(Rgb c)
{
    return c.r | (u32)c.g << 8 | (u32)c.b << 16;
}

static inline Rgb Unpack(Px v)
{
    return (Rgb){ (u8)v, (u8)(v >> 8), (u8)(v >> 16) };
}

// c over under by cover (0-16): Mix, two channels at a time (each sum stays under 4096, so neither
// reaches the other).
static inline Px MixPx(Px under, Px c, u32 cover)
{
    if (cover >= 16)
        return c;
    u32 rest = 16 - cover;
    return ((((under & 0xFF00FF) * rest + (c & 0xFF00FF) * cover) >> 4) & 0xFF00FF) |
           ((((under & 0xFF00) * rest + (c & 0xFF00) * cover) >> 4) & 0xFF00);
}

// A look's pixel px (r g b t, read as a number) over under: Over, two channels at a time (the app keeps
// each colour under 256, so nothing carries into the next one), with no tests: t 0 adds nothing of
// under, and a pixel that's all see-through (t 255, share 256) is black in the app's files, so it adds
// under whole.
static inline Px OverPx(Px under, u32 px)
{
    u32 k = Share(px >> 24);
    return (px & 0xFFFFFF) + ((((under & 0xFF00FF) * k) >> 8) & 0xFF00FF) + ((((under & 0xFF00) * k) >> 8) & 0xFF00);
}

// What a column holds, as the framebuffer's formats want it.
static inline u32 To565(Px v)
{
    return ((v << 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 19) & 0x001F);
}

static inline u32 Bgr(Px v)        // b | g << 8 | r << 16
{
    return __builtin_bswap32(v) >> 8;
}

// Where an item can draw: its columns and rows (inside its clip and the screen; x0 == x1: nowhere), and
// a text's characters' hash (texts are compared by it, their memory being reused).
typedef struct
{
    s16 x0, x1, y0, y1;
    u32 hash;
} Span;

typedef struct
{
    const OverlayItem  *items;
    u32                 count;
    u32                 kernPaToVa;
    const u8           *bands;      // the rows to draw: [from, to) pairs, multiples of 4
    u32                 bandCount;
    bool                whole;      // every row (out: true if the kernel made it so)
    u32                 pa;         // out: the buffer drawn into, 0 if none
    u32                 size;       // out
} ScreenArgs;

static u8   s_lengths[OVERLAY_MAX_ITEMS];   // text lengths, measured before entering the kernel
static Span s_spans[OVERLAY_MAX_ITEMS];
static u8   s_next[OVERLAY_MAX_ITEMS];      // per text: the first glyph that can still reach this column
static int  s_pen64[OVERLAY_MAX_ITEMS];     // and where that glyph's pen position is, in 1/64 pixels
static bool s_base[OVERLAY_MAX_ITEMS];      // drawn first (DrawScreenKernel)
static Px   s_baseColumn[SCREEN_HEIGHT];    // the base items' column
static Px   s_column[SCREEN_HEIGHT];
static u32  s_out[SCREEN_HEIGHT];           // a column in the framebuffer's bytes (4 at most a pixel)
static u32  s_screenPa, s_screenFmt, s_screenStride;    // what the last screen went into (0: none)

// The last screen's items, to see what changed (NULL or not valid: draw every row).
typedef struct
{
    u32         count;
    OverlayItem items[OVERLAY_MAX_ITEMS];
    Span        spans[OVERLAY_MAX_ITEMS];
} Kept;
static Kept *s_kept;
static bool  s_keptValid;
static struct
{
    u32 drawUs, flushUs, rows;
} s_screenTimes;

// An icon's pixel (x, y): 8x8 tiles, Z-order inside each (the SMDH layout).
static inline Rgb IconPixel(const u16 *icon, u32 x, u32 y)
{
    u32 tile = (y / 8) * 6 + x / 8;
    u32 inner = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
    u16 v = icon[tile * 64 + inner];
    return (Rgb){ (u8)(((v >> 11) & 31) << 3), (u8)(((v >> 5) & 63) << 2), (u8)((v & 31) << 3) };
}

// How much of pixel (x, y) of a w x h box with corners rounded at radius is inside it
// (0-16), as the app's draw.c: 4x4 samples in the corners, whole elsewhere.
static int RoundCoverage(int x, int y, int w, int h, int radius)
{
    if (x < 0 || y < 0 || x >= w || y >= h)
        return 0;
    int cx = x < radius ? radius : x >= w - radius ? w - radius : -1;
    int cy = y < radius ? radius : y >= h - radius ? h - radius : -1;
    if (cx < 0 || cy < 0)
        return 16;

    int limit = radius * 8 * radius * 8, inside = 0;
    for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++)
        {
            int dx = x * 8 + 2 * sx + 1 - cx * 8;
            int dy = y * 8 + 2 * sy + 1 - cy * 8;
            if (dx * dx + dy * dy <= limit)
                inside++;
        }
    return inside;
}

static inline int TextFont(const OverlayItem *it)
{
    return it->font < OV_FONTS ? it->font : 0;
}

// Where item it draws (the same order of kinds as DrawScreenKernel).
static Span ItemSpan(const OverlayItem *it, u32 length)
{
    int x0 = it->x, x1 = it->x, y0 = it->y, y1 = it->y;
    u32 hash = 0;
    if (it->image != NULL)
    {
        if (s_pack != NULL)
        {
            x0 = it->x + it->image->ox, x1 = x0 + (it->width ? it->width : it->image->w);
            y0 = it->y + it->image->oy, y1 = y0 + it->image->h;
        }
    }
    else if (it->pixels != NULL)
        x1 = x0 + it->width, y1 = y0 + it->height;
    else if (it->icon == NULL && it->text != NULL)
    {
        // Its glyphs' pictures (TextColumn draws glyph k from its pen's pixel + g->x).
        int  font = TextFont(it), pen64 = it->x << 6;
        bool any = false;
        hash = 2166136261u;
        for (u32 k = 0; k < length; k++)
        {
            const FontGlyph *g = GlyphIn(font, it->text[k]);
            hash = (hash ^ (u8)it->text[k]) * 16777619u;
            if (g->w > 0 && g->h > 0)
            {
                int left = Pixels(pen64) + g->x, top = it->y + g->y;
                x0 = !any || left < x0 ? left : x0;
                x1 = !any || left + g->w > x1 ? left + g->w : x1;
                y0 = !any || top < y0 ? top : y0;
                y1 = !any || top + g->h > y1 ? top + g->h : y1;
                any = true;
            }
            pen64 += g->adv64;
        }
        hash ^= length;
    }
    else if (it->icon != NULL)
        x1 = x0 + OVERLAY_ICON_SIZE, y1 = y0 + OVERLAY_ICON_SIZE;
    else
        x1 = x0 + it->width, y1 = y0 + it->height;

    if (it->clipTop != 0 || it->clipBottom != 0)
    {
        y0 = y0 > it->clipTop ? y0 : it->clipTop;
        y1 = y1 < it->clipBottom ? y1 : it->clipBottom;
    }
    x0 = x0 < 0 ? 0 : x0, x1 = x1 > SCREEN_WIDTH ? SCREEN_WIDTH : x1;
    y0 = y0 < 0 ? 0 : y0, y1 = y1 > SCREEN_HEIGHT ? SCREEN_HEIGHT : y1;
    if (x0 >= x1 || y0 >= y1)
        x0 = x1 = y0 = y1 = 0;
    return (Span){ (s16)x0, (s16)x1, (s16)y0, (s16)y1, hash };
}

// Whether two items draw the same pixels (a and b's memory holding the same, as their texts' hashes and
// their pictures' tags say).
static bool SameItem(const OverlayItem *a, const Span *sa, const OverlayItem *b, const Span *sb)
{
    return a->x == b->x && a->y == b->y && a->width == b->width && a->height == b->height &&
           a->color.r == b->color.r && a->color.g == b->color.g && a->color.b == b->color.b &&
           (a->text == NULL) == (b->text == NULL) && a->icon == b->icon && a->outline == b->outline &&
           a->radius == b->radius && a->font == b->font && a->capLeft == b->capLeft && a->capRight == b->capRight &&
           a->clipTop == b->clipTop && a->clipBottom == b->clipBottom && a->image == b->image &&
           a->pixels == b->pixels && a->tag == b->tag && sa->x0 == sb->x0 && sa->x1 == sb->x1 &&
           sa->y0 == sb->y0 && sa->y1 == sb->y1 && sa->hash == sb->hash;
}

// Blends an outline item's pixels in its column dx into column (the outer rounded box
// minus the inner one, outline pixels in).
static void OutlineColumn(const OverlayItem *it, int dx, Px *column, int top, int bottom)
{
    int w = it->width, h = it->height, t = it->outline, r = it->radius;
    int inner = r > t ? r - t : 0;
    Px  c = Pack(it->color);
    // Between the corners and away from the sides, only the top and bottom lines.
    bool straight = dx >= r && dx < w - r && dx >= t && dx < w - t;

    for (int dy = 0; dy < h; dy++)
    {
        if (straight && dy == t)
            dy = h - t;
        int y = it->y + dy;
        if (y < top || y >= bottom)
            continue;
        int cover = RoundCoverage(dx, dy, w, h, r) - RoundCoverage(dx - t, dy - t, w - 2 * t, h - 2 * t, inner);
        if (cover > 0)
            column[y] = MixPx(column[y], c, (u32)cover);
    }
}

// A filled rectangle's column dx (rounded at radius, its corners smoothed).
static void FillColumn(const OverlayItem *it, int dx, Px *column, int top, int bottom)
{
    Px   c = Pack(it->color);
    bool corner = it->radius > 0 && (dx < it->radius || dx >= (int)it->width - it->radius);
    for (int y = top; y < bottom; y++)
    {
        int dy = y - it->y;
        if (corner || (it->radius > 0 && (dy < it->radius || dy >= (int)it->height - it->radius)))
        {
            int cover = RoundCoverage(dx, dy, it->width, it->height, it->radius);
            if (cover > 0)
                column[y] = MixPx(column[y], c, (u32)cover);
        }
        else
            column[y] = c;
    }
}

// Blends text item i's pixels in screen column x into column. Columns are drawn left
// to right, and s_next/s_pen64 move along the text with them.
static void TextColumn(const OverlayItem *it, u32 i, int x, Px *column, int top, int bottom)
{
    const int   font = TextFont(it);
    const Face *face = &s_faces[font];
    while (s_next[i] < s_lengths[i] && Pixels(s_pen64[i]) + face->maxRight <= x)
        s_pen64[i] += GlyphIn(font, it->text[s_next[i]++])->adv64;     // ends left of x: done

    const Px c = Pack(it->color);
    int pen64 = s_pen64[i];
    for (u32 k = s_next[i]; k < s_lengths[i] && Pixels(pen64) + face->minX <= x; k++)
    {
        const FontGlyph *g = GlyphIn(font, it->text[k]);
        int col = x - (Pixels(pen64) + g->x);
        if (col >= 0 && col < g->w)
        {
            int y = it->y + g->y, from = top > y ? top - y : 0, to = bottom - y < g->h ? bottom - y : g->h;
            const u8 *alpha = face->alpha + g->off + col + from * g->w;
            for (int row = from; row < to; row++, alpha += g->w)
                if (*alpha != 0)
                    column[y + row] = MixPx(column[y + row], c, Cover(*alpha));
        }
        pen64 += g->adv64;
    }
}

_Static_assert(OVERLAY_SEGMENT_ROWS == 8, "ImageColumn takes a whole segment as 8 pixels");

// Which of the look's picture columns an image item draws in its column dx (of how wide it's drawn):
// where that column's run of segments starts (pictures drawn wider or narrower keep their ends and
// repeat, or leave out, their middle), or NO_RUN if it draws nothing there.
#define NO_RUN  0x10000u

static inline u32 ImageRun(const OverlayItem *it, int dx)
{
    const OvImage *img = it->image;
    int w = it->width ? it->width : img->w, sx = dx;
    if (w != img->w)
    {
        int left = it->capLeft < img->w ? it->capLeft : img->w - 1;
        if (dx < left)
            sx = dx;
        else if (dx >= w - it->capRight)
            sx = img->w - (w - dx);
        else
            sx = left;
        if (sx < 0 || sx >= img->w)
            return NO_RUN;
    }
    return ((const u16 *)(s_pack->bytes + img->xmap))[sx];
}

// An image item's picture column (ImageRun) into column. A segment at a time: a whole one that's all
// opaque is copied, one that's all see-through left out.
static void ImageColumn(const OverlayItem *it, u32 runStart, Px *column, int top, int bottom)
{
    if (runStart == NO_RUN)
        return;
    const OvImage *img = it->image;
    const int  y0 = it->y + img->oy;
    const int  from = top > y0 ? top - y0 : 0, to = bottom - y0 < img->h ? bottom - y0 : img->h;
    const u16 *run = s_pack->columns + runStart;
    const u32 *segments = (const u32 *)s_pack->segments;
    for (int sy = from; sy < to; )
    {
#ifdef OVERLAY_THEME_CHECK          // (a PC test: every lookup inside the pack)
        OVERLAY_THEME_CHECK(sy >= 0 && runStart + (u32)sy / OVERLAY_SEGMENT_ROWS < s_pack->columnCount &&
                            run[sy >> 3] < s_pack->segmentCount && y0 + sy >= 0 && y0 + sy < SCREEN_HEIGHT);
#endif
        const u32 *px = segments + (u32)run[sy >> 3] * OVERLAY_SEGMENT_ROWS + (sy & 7);
        Px        *out = column + (y0 + sy);
        if ((sy & 7) == 0 && sy + OVERLAY_SEGMENT_ROWS <= to)
        {
            u32 p0 = px[0], p1 = px[1], p2 = px[2], p3 = px[3], p4 = px[4], p5 = px[5], p6 = px[6], p7 = px[7];
            if ((p0 | p1 | p2 | p3 | p4 | p5 | p6 | p7) < 0x01000000)        // every t is 0
                out[0] = p0, out[1] = p1, out[2] = p2, out[3] = p3, out[4] = p4, out[5] = p5, out[6] = p6, out[7] = p7;
            else if (((p0 & p1 & p2 & p3 & p4 & p5 & p6 & p7) >> 24) != 255)  // not every t is 255
                out[0] = OverPx(out[0], p0), out[1] = OverPx(out[1], p1), out[2] = OverPx(out[2], p2),
                out[3] = OverPx(out[3], p3), out[4] = OverPx(out[4], p4), out[5] = OverPx(out[5], p5),
                out[6] = OverPx(out[6], p6), out[7] = OverPx(out[7], p7);
            sy += OVERLAY_SEGMENT_ROWS;
            continue;
        }
        int end = (sy | (OVERLAY_SEGMENT_ROWS - 1)) + 1;
        end = end < to ? end : to;
        for (; sy < end; sy++, px++, out++)
            *out = OverPx(*out, *px);
    }
}

// A picture in pixels: its column dx into column.
static void PixelsColumn(const OverlayItem *it, int dx, Px *column, int top, int bottom)
{
    const u32 *px = (const u32 *)it->pixels + (u32)dx * it->height;
    for (int y = top; y < bottom; y++)
        column[y] = OverPx(column[y], px[y - it->y]);
}

// A 48x48 icon's column dx.
static void IconColumn(const OverlayItem *it, int dx, Px *column, int top, int bottom)
{
    for (int y = top; y < bottom; y++)
        column[y] = Pack(IconPixel(it->icon, (u32)dx, (u32)(y - it->y)));
}

// Rows [from, to) of column c (multiples of 4) into the framebuffer at dst (where row to - 1 goes), in
// its format: put together in s_out as whole words first, then copied in one go.
static void WriteColumn(u8 *dst, const Px *c, int from, int to, u32 fmt, u32 bpp)
{
    u32 *w = s_out;
    if (fmt == GSP_RGB565_OES)          // SM3DL's and NSMB2's
        for (int y = to - 1; y > from; y -= 2)
            *w++ = To565(c[y]) | To565(c[y - 1]) << 16;
    else if (fmt == GSP_BGR8_OES)       // 4 pixels in 3 words
        for (int y = to - 1; y > from; y -= 4, w += 3)
        {
            u32 q0 = Bgr(c[y]), q1 = Bgr(c[y - 1]), q2 = Bgr(c[y - 2]), q3 = Bgr(c[y - 3]);
            w[0] = q0 | q1 << 24;
            w[1] = q1 >> 8 | q2 << 16;
            w[2] = q2 >> 16 | q3 << 8;
        }
    else if (fmt == GSP_RGBA8_OES)      // bytes: A, B, G, R
        for (int y = to - 1; y >= from; y--)
            *w++ = __builtin_bswap32(c[y]) | 0xFF;
    else
    {
        u8 *o = (u8 *)s_out;
        for (int y = to - 1; y >= from; y--, o += bpp)
        {
            u8 raw[4];
            Encode(fmt, Unpack(c[y]), raw);
            memcpy(o, raw, bpp);
        }
    }
    memcpy(dst, s_out, (u32)(to - from) * bpp);
}

// Kernel mode: each band of rows, a screen column at a time: black, then the items in order, then
// written out, so every pixel drawn gets its final colour once. Every row if the screen's buffer
// (or format) isn't the one the last screen went into.
//
// The base items (s_base: pictures of the look that no earlier item outside the base overlaps) go
// first, into s_baseColumn, which is made again only when one of them reads another picture column
// than in the last screen column (backgrounds and rows are mostly the same across the screen); the
// other items go over a copy of it. A column with nothing over its base, after one that was the same,
// is the same pixels: the last column's bytes are written again.
static void DrawScreenKernel(ScreenArgs *a)
{
    static const u8 ALL[2] = { 0, SCREEN_HEIGHT };
    static u32      keys[OVERLAY_MAX_ITEMS], keyCount;
    static u8       baseList[OVERLAY_MAX_ITEMS], otherList[OVERLAY_MAX_ITEMS];
    static s16      tops[OVERLAY_MAX_ITEMS], bottoms[OVERLAY_MAX_ITEMS];
    static bool     changes[SCREEN_WIDTH + 1];
    u32             fmt, bpp, stride;

    a->pa = CurrentBuffer(&fmt, &bpp, &stride);
    a->size = SCREEN_WIDTH * stride;
    if (a->pa == 0)
    {
        s_screenPa = 0;
        return;
    }
    if (a->pa != s_screenPa || fmt != s_screenFmt || stride != s_screenStride)
        a->whole = true;
    const u8 *bands = a->whole ? ALL : a->bands;
    u32       bandCount = a->whole ? 1 : a->bandCount;
    u8       *fb = (u8 *)(a->pa + a->kernPaToVa);

    for (u32 b = 0; b < bandCount; b++)
    {
        const int from = bands[2 * b], to = bands[2 * b + 1];
        const u32 bytes = (u32)(to - from) * bpp;
        bool      haveBase = false, plainBefore = false;
        u32       baseCount = 0, otherCount = 0;

        // The rows each item has in this band, and the columns where an item starts or stops (where
        // the lists of items drawn change).
        memset(changes, 0, sizeof(changes));
        changes[0] = true;
        for (u32 i = 0; i < a->count; i++)
        {
            const Span *sp = &s_spans[i];
            s_next[i] = 0;
            s_pen64[i] = a->items[i].x << 6;
            tops[i] = (s16)(sp->y0 > from ? sp->y0 : from);
            bottoms[i] = (s16)(sp->y1 < to ? sp->y1 : to);
            if (sp->x0 < sp->x1 && tops[i] < bottoms[i])
                changes[sp->x0] = changes[sp->x1] = true;
        }

        for (int x = 0; x < SCREEN_WIDTH; x++)
        {
            if (changes[x])         // the items drawn from here on, in order: the base's and the others
            {
                baseCount = otherCount = 0;
                for (u32 i = 0; i < a->count; i++)
                    if (tops[i] < bottoms[i] && x >= s_spans[i].x0 && x < s_spans[i].x1)
                    {
                        if (s_base[i])
                            baseList[baseCount++] = (u8)i;
                        else
                            otherList[otherCount++] = (u8)i;
                    }
            }

            // The base, made again unless its items read the same picture columns as in the last column.
            bool same = haveBase && baseCount == keyCount;
            for (u32 k = 0; k < baseCount; k++)
            {
                const OverlayItem *it = &a->items[baseList[k]];
                u32 key = (u32)baseList[k] << 17 | ImageRun(it, x - (it->x + it->image->ox));
                same = same && keys[k] == key;
                keys[k] = key;
            }
            if (!same)
            {
                memset(s_baseColumn + from, 0, (u32)(to - from) * sizeof(Px));
                for (u32 k = 0; k < baseCount; k++)
                {
                    u32 i = baseList[k];
                    ImageColumn(&a->items[i], keys[k] & 0x1FFFF, s_baseColumn, tops[i], bottoms[i]);
                }
                keyCount = baseCount;
                haveBase = true;
            }

            // The other items, over a copy of it.
            const bool over = otherCount > 0;
            if (over)
                memcpy(s_column + from, s_baseColumn + from, (u32)(to - from) * sizeof(Px));
            for (u32 k = 0; k < otherCount; k++)
            {
                const u32          i = otherList[k];
                const OverlayItem *it = &a->items[i];
                const int          top = tops[i], bottom = bottoms[i];
                if (it->image != NULL)
                    ImageColumn(it, ImageRun(it, x - (it->x + it->image->ox)), s_column, top, bottom);
                else if (it->pixels != NULL)
                    PixelsColumn(it, x - it->x, s_column, top, bottom);
                else if (it->icon == NULL && it->text != NULL)
                    TextColumn(it, i, x, s_column, top, bottom);     // a glyph can start left of it->x
                else if (it->icon != NULL)
                    IconColumn(it, x - it->x, s_column, top, bottom);
                else if (it->outline > 0)
                    OutlineColumn(it, x - it->x, s_column, top, bottom);
                else
                    FillColumn(it, x - it->x, s_column, top, bottom);
            }

            u8 *dst = fb + x * stride + (u32)(SCREEN_HEIGHT - to) * bpp;
            if (!over && same && plainBefore)
                memcpy(dst, s_out, bytes);          // the last column's pixels
            else
                WriteColumn(dst, over ? s_column : s_baseColumn, from, to, fmt, bpp);
            plainBefore = !over;
        }
    }
    s_screenPa = a->pa, s_screenFmt = fmt, s_screenStride = stride;
}

// Marks the 4-row groups a span touches.
static void MarkRows(bool *groups, const Span *s)
{
    for (int g = s->y0 / 4; g * 4 < s->y1; g++)
        groups[g] = true;
}

#define BAND_GAP    12      // rows between two bands that are drawn anyway, to make one

static inline bool Overlap(const Span *a, const Span *b)
{
    return a->x0 < b->x1 && b->x0 < a->x1 && a->y0 < b->y1 && b->y0 < a->y1;
}

void Overlay_DrawScreen(const OverlayItem *items, u32 count)
{
    static u8  bands[SCREEN_HEIGHT / 4 * 2];
    bool       groups[SCREEN_HEIGHT / 4];
    ScreenArgs args = { items, count < OVERLAY_MAX_ITEMS ? count : OVERLAY_MAX_ITEMS, KernPaToVa(), bands, 0, false,
                        0, 0 };

    for (u32 i = 0; i < args.count; i++)
    {
        size_t length = items[i].text ? strlen(items[i].text) : 0;
        s_lengths[i] = (u8)(length < 255 ? length : 255);
        s_spans[i] = ItemSpan(&items[i], s_lengths[i]);
    }

    // The base: pictures of the look that can be drawn before everything else, because no earlier item
    // that isn't in the base touches their pixels (the order of items that don't overlap doesn't matter).
    for (u32 i = 0; i < args.count; i++)
    {
        s_base[i] = items[i].image != NULL && s_pack != NULL && s_spans[i].x0 < s_spans[i].x1;
        for (u32 j = 0; j < i && s_base[i]; j++)
            if (!s_base[j] && Overlap(&s_spans[i], &s_spans[j]))
                s_base[i] = false;
    }

    // The rows to draw: wherever an item isn't the one drawn there last time (items compared in order:
    // a row whose items are all the same, in the same order, comes out the same), or all of them.
    args.whole = s_kept == NULL || !s_keptValid;
    memset(groups, args.whole, sizeof(groups));
    if (!args.whole)
    {
        u32 n = args.count > s_kept->count ? args.count : s_kept->count;
        for (u32 i = 0; i < n; i++)
        {
            bool before = i < s_kept->count, now = i < args.count;
            if (before && now && SameItem(&items[i], &s_spans[i], &s_kept->items[i], &s_kept->spans[i]))
                continue;
            if (before)
                MarkRows(groups, &s_kept->spans[i]);
            if (now)
                MarkRows(groups, &s_spans[i]);
        }
    }
    // Bands of rows, a few rows apart at least (each band goes through the items again).
    u32 rows = 0;
    for (int g = 0; g < SCREEN_HEIGHT / 4; g++)
    {
        if (!groups[g])
            continue;
        if (args.bandCount > 0 && g * 4 - bands[2 * args.bandCount - 1] <= BAND_GAP)
        {
            u8 *end = &bands[2 * args.bandCount - 1];
            rows += (u32)(g * 4 + 4 - *end);
            *end = (u8)(g * 4 + 4);
        }
        else
        {
            bands[2 * args.bandCount] = (u8)(g * 4);
            bands[2 * args.bandCount + 1] = (u8)(g * 4 + 4);
            args.bandCount++;
            rows += 4;
        }
    }

    s_screenTimes.drawUs = s_screenTimes.flushUs = s_screenTimes.rows = 0;
    if (args.bandCount == 0)
        return;                     // nothing changed
    u64 start = svcGetSystemTick();
    svcCustomBackdoor(DrawScreenKernel, &args);
    u64 drawn = svcGetSystemTick();
    if (args.pa != 0)
        svcFlushDataCacheRange((void *)(args.pa + args.kernPaToVa), args.size);     // let the LCD see it
    u64 flushed = svcGetSystemTick();
    s_screenTimes.drawUs = (u32)((drawn - start) / CPU_TICKS_PER_USEC);
    s_screenTimes.flushUs = (u32)((flushed - drawn) / CPU_TICKS_PER_USEC);
    s_screenTimes.rows = args.pa == 0 ? 0 : args.whole ? SCREEN_HEIGHT : rows;

    // Kept to compare the next screen with (without room for it, every row is drawn each time).
    s_keptValid = false;
    if (args.pa == 0)
        return;
    if (s_kept == NULL)
        s_kept = malloc(sizeof(Kept));
    if (s_kept != NULL)
    {
        s_kept->count = args.count;
        memcpy(s_kept->items, items, args.count * sizeof(OverlayItem));
        memcpy(s_kept->spans, s_spans, args.count * sizeof(Span));
        s_keptValid = true;
    }
}

void Overlay_ForgetScreen(bool release)
{
    s_keptValid = false;
    if (release)
    {
        free(s_kept);
        s_kept = NULL;
    }
}

void Overlay_ScreenTimes(u32 *drawUs, u32 *flushUs, u32 *rows)
{
    *drawUs = s_screenTimes.drawUs;
    *flushUs = s_screenTimes.flushUs;
    *rows = s_screenTimes.rows;
}
