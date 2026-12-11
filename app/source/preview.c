// Pictures of the themes (preview.h).
#include "preview.h"
#include "draw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "preview_modern_png.h"
#include "preview_3ds_png.h"

#ifndef PREVIEW_ROOT
#define PREVIEW_ROOT    ""          // (a PC test puts the SD card's folders somewhere else)
#endif

#define PREVIEW_BYTES   (PREVIEW_W * PREVIEW_H * 3)
#define ICON_PIXELS     (48 * 48)

// The themes that come with the app.
static const struct
{
    const char *theme;
    const u8   *png;
    const __typeof__(preview_modern_png_size) *size;   // (bin2o's type for it)
} BUILT_IN[] =
{
    { "modern", preview_modern_png, &preview_modern_png_size },
    { "3ds", preview_3ds_png, &preview_3ds_png_size },
};

// ---- PNG

static u32 Be32(const u8 *p)
{
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static int Paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

bool Preview_Decode(const u8 *png, size_t size, u8 *rgb)
{
    static const u8 SIGNATURE[8] = { 137, 'P', 'N', 'G', 13, 10, 26, 10 };
    if (png == NULL || size < 8 || memcmp(png, SIGNATURE, 8) != 0)
        return false;

    // The header, then the image data (in any number of IDAT chunks) put back together.
    int    channels = 0;
    u8    *packed = NULL, *raw = NULL;
    size_t packedSize = 0, at = 8;
    bool   ok = false, ended = false;
    while (at + 12 <= size && !ended)
    {
        u32 length = Be32(png + at);
        const u8 *type = png + at + 4, *data = png + at + 8;
        if (length > size - at - 12)
            goto done;                  // cut short
        if (memcmp(type, "IHDR", 4) == 0)
        {
            // PREVIEW_W x PREVIEW_H, 8 bits, RGB (2) or RGBA (6), deflate, filters 0, no interlacing.
            if (at != 8 || length != 13 || Be32(data) != PREVIEW_W || Be32(data + 4) != PREVIEW_H ||
                data[8] != 8 || (data[9] != 2 && data[9] != 6) || data[10] != 0 || data[11] != 0 || data[12] != 0)
                goto done;
            channels = data[9] == 2 ? 3 : 4;
        }
        else if (memcmp(type, "IDAT", 4) == 0)
        {
            if (channels == 0)
                goto done;
            if (packed == NULL)
                packed = malloc(size);  // (all the IDATs together are shorter than the file)
            if (packed == NULL)
                goto done;
            memcpy(packed + packedSize, data, length);
            packedSize += length;
        }
        else if (memcmp(type, "IEND", 4) == 0)
            ended = true;
        else if (!(type[0] & 0x20) && memcmp(type, "PLTE", 4) != 0)
            goto done;                  // a chunk it must understand, and doesn't
        at += 12 + length;
    }
    if (channels == 0 || packedSize == 0)
        goto done;

    // Each row: a filter byte, then its pixels.
    const size_t stride = (size_t)PREVIEW_W * channels, rawSize = (stride + 1) * PREVIEW_H;
    raw = malloc(rawSize);
    uLongf got = rawSize;
    if (raw == NULL || uncompress(raw, &got, packed, packedSize) != Z_OK || got != rawSize)
        goto done;
    for (int y = 0; y < PREVIEW_H; y++)
    {
        u8 *row = raw + y * (stride + 1), *line = row + 1;
        const u8 *up = y > 0 ? raw + (y - 1) * (stride + 1) + 1 : NULL;
        for (size_t i = 0; i < stride; i++)
        {
            int left = i >= (size_t)channels ? line[i - channels] : 0;
            int above = up != NULL ? up[i] : 0;
            int corner = up != NULL && i >= (size_t)channels ? up[i - channels] : 0;
            switch (row[0])
            {
                case 0: break;
                case 1: line[i] = (u8)(line[i] + left); break;
                case 2: line[i] = (u8)(line[i] + above); break;
                case 3: line[i] = (u8)(line[i] + (left + above) / 2); break;
                case 4: line[i] = (u8)(line[i] + Paeth(left, above, corner)); break;
                default: goto done;
            }
        }
        for (int x = 0; x < PREVIEW_W; x++)
            memcpy(rgb + (y * PREVIEW_W + x) * 3, line + x * channels, 3);
    }
    ok = true;

done:
    free(packed);
    free(raw);
    return ok;
}

// ---- Kept pictures

#define KEPT        3           // pictures kept whole (each 288 KB)
#define KEPT_NONE   16          // themes found to have none
#define KEPT_ICONS  16          // icons made
#define KEPT_SHOWN  4           // pictures made smaller for the screen

typedef struct
{
    char theme[16];
    u8  *rgb;
    u32  used;
} Kept;

typedef struct
{
    char theme[16];
    u16  icon[ICON_PIXELS];
} KeptIcon;

typedef struct
{
    char theme[16];
    int  w, h;
    u8  *rgb;
    u32  used;
} Shown;

static Kept     s_kept[KEPT];
static char     s_none[KEPT_NONE][16];
static int      s_noneCount;
static KeptIcon s_icons[KEPT_ICONS];
static int      s_iconCount;
static Shown    s_shown[KEPT_SHOWN];
static u32      s_clock;

void Preview_Forget(void)
{
    for (int i = 0; i < KEPT; i++)
    {
        free(s_kept[i].rgb);
        s_kept[i].rgb = NULL;
        s_kept[i].theme[0] = '\0';
    }
    for (int i = 0; i < KEPT_SHOWN; i++)
    {
        free(s_shown[i].rgb);
        s_shown[i].rgb = NULL;
        s_shown[i].theme[0] = '\0';
    }
    s_noneCount = 0;
    s_iconCount = 0;
}

static bool Plain(const char *theme)
{
    size_t n = theme != NULL ? strlen(theme) : 0;
    if (n == 0 || n > 15)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!((theme[i] >= 'a' && theme[i] <= 'z') || (theme[i] >= '0' && theme[i] <= '9') || theme[i] == '_' || theme[i] == '-'))
            return false;
    return true;
}

// The theme's PNG from the SD card (the store's, else one beside the add-on), malloc'd.
static u8 *ReadFile(const char *theme, size_t *size)
{
    static const char *const FOLDERS[] = { "/achievements/store", "/achievements/themes" };
    for (size_t k = 0; k < sizeof(FOLDERS) / sizeof(FOLDERS[0]); k++)
    {
        char path[96];
        snprintf(path, sizeof(path), PREVIEW_ROOT "%s/%s.png", FOLDERS[k], theme);
        FILE *f = fopen(path, "rb");
        if (f == NULL)
            continue;
        u8 *data = malloc(PREVIEW_FILE_MOST + 1);
        size_t got = data != NULL ? fread(data, 1, PREVIEW_FILE_MOST + 1, f) : 0;
        fclose(f);
        if (data != NULL && got > 0 && got <= PREVIEW_FILE_MOST)
        {
            *size = got;
            return data;
        }
        free(data);
    }
    return NULL;
}

const u8 *Preview_Get(const char *theme)
{
    if (!Plain(theme))
        return NULL;
    for (int i = 0; i < KEPT; i++)
        if (s_kept[i].rgb != NULL && strcmp(s_kept[i].theme, theme) == 0)
        {
            s_kept[i].used = ++s_clock;
            return s_kept[i].rgb;
        }
    for (int i = 0; i < s_noneCount; i++)
        if (strcmp(s_none[i], theme) == 0)
            return NULL;

    // Read it into the slot used longest ago.
    Kept *slot = &s_kept[0];
    for (int i = 1; i < KEPT; i++)
        if (s_kept[i].rgb == NULL || (slot->rgb != NULL && s_kept[i].used < slot->used))
            slot = &s_kept[i];
    u8 *rgb = slot->rgb != NULL ? slot->rgb : malloc(PREVIEW_BYTES);
    bool ok = false;
    if (rgb != NULL)
    {
        size_t built = 0;
        for (; built < sizeof(BUILT_IN) / sizeof(BUILT_IN[0]); built++)
            if (strcmp(BUILT_IN[built].theme, theme) == 0)
                break;
        if (built < sizeof(BUILT_IN) / sizeof(BUILT_IN[0]))
            ok = Preview_Decode(BUILT_IN[built].png, *BUILT_IN[built].size, rgb);
        else
        {
            size_t size = 0;
            u8 *png = ReadFile(theme, &size);
            ok = png != NULL && Preview_Decode(png, size, rgb);
            free(png);
        }
    }
    if (!ok)
    {
        if (rgb != slot->rgb)
            free(rgb);
        else
            slot->theme[0] = '\0';          // (its picture was written over)
        if (s_noneCount < KEPT_NONE)
            strcpy(s_none[s_noneCount++], theme);
        return NULL;
    }
    slot->rgb = rgb;
    strcpy(slot->theme, theme);
    slot->used = ++s_clock;
    // (A picture made smaller from what was in this slot before is still right: it's kept by theme.)
    return rgb;
}

const u16 *Preview_Icon(const char *theme)
{
    if (!Plain(theme))
        return NULL;
    for (int i = 0; i < s_iconCount; i++)
        if (strcmp(s_icons[i].theme, theme) == 0)
            return s_icons[i].icon;
    const u8 *rgb = Preview_Get(theme);
    if (rgb == NULL)
        return NULL;
    KeptIcon *k = &s_icons[s_iconCount < KEPT_ICONS ? s_iconCount++ : KEPT_ICONS - 1];
    strcpy(k->theme, theme);
    // The left of the screen (PREVIEW_H x PREVIEW_H), each icon pixel the average of 5 x 5.
    const int step = PREVIEW_H / 48;
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 48; x++)
        {
            int sum[3] = { 0, 0, 0 };
            for (int dy = 0; dy < step; dy++)
                for (int dx = 0; dx < step; dx++)
                {
                    const u8 *p = rgb + ((y * step + dy) * PREVIEW_W + x * step + dx) * 3;
                    sum[0] += p[0], sum[1] += p[1], sum[2] += p[2];
                }
            int n = step * step, r = sum[0] / n, g = sum[1] / n, b = sum[2] / n;
            u16 v = (u16)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
            int in = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
            k->icon[(y / 8 * 6 + x / 8) * 64 + in] = v != 0 ? v : 0x0821;    // (pure black is left out of icons)
        }
    return k->icon;
}

bool Preview_Draw(gfxScreen_t screen, const char *theme, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0 || w > PREVIEW_W || h > PREVIEW_H || !Plain(theme))
        return false;
    Shown *shown = NULL;
    for (int i = 0; i < KEPT_SHOWN && shown == NULL; i++)
        if (s_shown[i].rgb != NULL && s_shown[i].w == w && s_shown[i].h == h && strcmp(s_shown[i].theme, theme) == 0)
            shown = &s_shown[i];
    if (shown == NULL)
    {
        const u8 *rgb = Preview_Get(theme);
        if (rgb == NULL)
            return false;
        shown = &s_shown[0];
        for (int i = 1; i < KEPT_SHOWN; i++)
            if (s_shown[i].rgb == NULL || (shown->rgb != NULL && s_shown[i].used < shown->used))
                shown = &s_shown[i];
        free(shown->rgb);
        shown->rgb = malloc((size_t)w * h * 3);
        if (shown->rgb == NULL)
        {
            shown->theme[0] = '\0';
            return false;
        }
        // Each pixel the average of the picture's pixels it covers.
        for (int oy = 0; oy < h; oy++)
        {
            int y0 = oy * PREVIEW_H / h, y1 = (oy + 1) * PREVIEW_H / h;
            y1 = y1 > y0 ? y1 : y0 + 1;
            for (int ox = 0; ox < w; ox++)
            {
                int x0 = ox * PREVIEW_W / w, x1 = (ox + 1) * PREVIEW_W / w;
                x1 = x1 > x0 ? x1 : x0 + 1;
                int sum[3] = { 0, 0, 0 }, n = (x1 - x0) * (y1 - y0);
                for (int sy = y0; sy < y1; sy++)
                    for (int sx = x0; sx < x1; sx++)
                    {
                        const u8 *p = rgb + (sy * PREVIEW_W + sx) * 3;
                        sum[0] += p[0], sum[1] += p[1], sum[2] += p[2];
                    }
                u8 *o = shown->rgb + (oy * w + ox) * 3;
                o[0] = (u8)(sum[0] / n), o[1] = (u8)(sum[1] / n), o[2] = (u8)(sum[2] / n);
            }
        }
        strcpy(shown->theme, theme);
        shown->w = w, shown->h = h;
    }
    shown->used = ++s_clock;
    Draw_Image(screen, x, y, w, h, shown->rgb);
    return true;
}
