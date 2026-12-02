#include "overlay_theme.h"

#include <stddef.h>
#include <string.h>

// Checks every number in a theme look's pack before anything is drawn from it: the tracker draws
// in kernel mode, where reading outside the file could stop the console.

_Static_assert(sizeof(OvGlyph) == 8, "a glyph as font_inter.h's FontGlyph");
_Static_assert(sizeof(OvImage) == 12, "OvImage is read straight from the file");
_Static_assert(sizeof(OvColor) == 4, "OvColor is read straight from the file");

// [offset, offset + bytes) is inside size, offset a multiple of align.
static bool Inside(uint32_t offset, uint32_t bytes, uint32_t size, uint32_t align)
{
    return offset % align == 0 && offset <= size && bytes <= size - offset;
}

static bool ReadFont(OvPack *pack, const OvPackHeader *h, int f)
{
    pack->glyphs[f] = NULL;
    pack->alpha[f] = NULL;
    pack->minX[f] = 0;
    pack->maxRight[f] = 0;
    if (h->font[f] == 0)
        return true;
    uint32_t table = OVERLAY_GLYPHS * sizeof(OvGlyph);
    if (!Inside(h->font[f], table, pack->size, 4) || !Inside(h->font[f] + table, h->fontBytes[f], pack->size, 1))
        return false;

    const OvGlyph *glyphs = (const OvGlyph *)(pack->bytes + h->font[f]);
    int minX = 0, maxRight = 0;
    for (int c = 0; c < OVERLAY_GLYPHS; c++)
    {
        const OvGlyph *g = &glyphs[c];
        if (g->w > 64 || g->h > 64 || g->x < -32 || g->x > 64 || g->y < -32 || g->y > 64 || g->adv64 > 64 * 64)
            return false;
        if ((uint32_t)g->off + (uint32_t)g->w * g->h > h->fontBytes[f])
            return false;
        if (g->w > 0 && g->x < minX)
            minX = g->x;
        if (g->w > 0 && g->x + g->w > maxRight)
            maxRight = g->x + g->w;
    }
    pack->glyphs[f] = glyphs;
    pack->alpha[f] = pack->bytes + h->font[f] + table;
    pack->minX[f] = minX;
    pack->maxRight[f] = maxRight;
    return true;
}

bool OvPack_Read(OvPack *pack, const uint8_t *bytes, uint32_t size)
{
    memset(pack, 0, sizeof(*pack));
    if (bytes == NULL || size < sizeof(OvPackHeader) || ((uintptr_t)bytes & 3) != 0)
        return false;
    pack->bytes = bytes;
    pack->size = size;

    OvPackHeader h;
    memcpy(&h, bytes, sizeof(h));
    if (!Inside(h.images, OV_IMAGES * sizeof(OvImage), size, 4) ||
        h.columnCount > 0x10000 || !Inside(h.columns, h.columnCount * 2, size, 2) ||
        h.segmentCount > 0x10000 || !Inside(h.segments, h.segmentCount * OVERLAY_SEGMENT_ROWS * 4, size, 4))
        return false;
    pack->images = (const OvImage *)(bytes + h.images);
    pack->columns = (const uint16_t *)(bytes + h.columns);
    pack->columnCount = h.columnCount;
    pack->segments = bytes + h.segments;
    pack->segmentCount = h.segmentCount;

    for (int f = 0; f < OV_FONTS; f++)
        if (!ReadFont(pack, &h, f))
            return false;

    // Every column of every picture: its run is in columns, and each segment number in it is a segment.
    for (int i = 0; i < OV_IMAGES; i++)
    {
        const OvImage *img = &pack->images[i];
        if (img->w == 0)
            continue;
        if (img->w > OVERLAY_SCREEN_W || img->h == 0 || img->h > OVERLAY_SCREEN_H ||
            img->ox < -OVERLAY_SCREEN_W || img->ox > OVERLAY_SCREEN_W ||
            img->oy < -OVERLAY_SCREEN_H || img->oy > OVERLAY_SCREEN_H || !Inside(img->xmap, img->w * 2u, size, 2))
            return false;
        uint32_t runs = (img->h + OVERLAY_SEGMENT_ROWS - 1) / OVERLAY_SEGMENT_ROWS;
        const uint16_t *xmap = (const uint16_t *)(bytes + img->xmap);
        for (int x = 0; x < img->w; x++)
        {
            if ((uint32_t)xmap[x] + runs > pack->columnCount)
                return false;
            for (uint32_t k = 0; k < runs; k++)
                if (pack->columns[xmap[x] + k] >= pack->segmentCount)
                    return false;
        }
    }
    return true;
}

static bool TextOk(OvText *t)
{
    t->format[sizeof(t->format) - 1] = '\0';
    return t->show <= OV_SHOW_POSITION && t->align <= OV_CENTRE && t->font < OV_FONTS && t->joinNext <= 1 &&
           t->x >= -OVERLAY_SCREEN_W && t->x <= 2 * OVERLAY_SCREEN_W && t->y >= -64 && t->y <= OVERLAY_SCREEN_H &&
           t->joinDy >= -64 && t->joinDy <= 64;
}

static bool Between(int v, int lo, int hi)
{
    return v >= lo && v <= hi;
}

bool OvLayout_Check(OverlayLayout *l)
{
    if (l->size != sizeof(OverlayLayout))
        return false;
    for (int f = 0; f < OV_FONTS; f++)
        if (!Between(l->lineH[f], 1, 64))
            return false;

    OvList *li = &l->list;
    li->pointsFormat[sizeof(li->pointsFormat) - 1] = '\0';
    if (!Between(li->pitch, 8, OVERLAY_SCREEN_H) || !Between(li->height, 1, OVERLAY_SCREEN_H) ||
        !Between(li->view, li->pitch, OVERLAY_SCREEN_H) || !Between(li->top, -OVERLAY_SCREEN_H, OVERLAY_SCREEN_H) ||
        !Between(li->clipTop, 0, OVERLAY_SCREEN_H) || !Between(li->clipBottom, li->clipTop, OVERLAY_SCREEN_H) ||
        !Between(li->iconSize, 8, 48) || !Between(li->descLines, 1, 4) || !Between(li->descLineH, 1, 64) ||
        !Between(li->descWidth, 1, OVERLAY_SCREEN_W) || li->emptyAlign > OV_CENTRE)
        return false;
    for (int i = 0; i < 4; i++)
        if (!TextOk(&li->texts[i]))
            return false;
    if (li->bar.h > 0 && (li->bar.leftText >= 4 || li->bar.rightText >= 4 || li->bar.h > 32 || li->bar.radius < 0))
        return false;
    if (li->scroll.w > 0 && (li->scroll.w > 32 || !Between(li->scroll.h, 1, OVERLAY_SCREEN_H) || li->scroll.radius < 0))
        return false;

    OvDetails *d = &l->details;
    d->pointsFormat[sizeof(d->pointsFormat) - 1] = '\0';
    if (!Between(d->nameLines, 1, 6) || !Between(d->nameLineH, 1, 64) || !Between(d->descLineH, 1, 64) ||
        !Between(d->nameWidth, 1, OVERLAY_SCREEN_W) || !Between(d->bottom, 0, OVERLAY_SCREEN_H) ||
        !Between(d->partLines, 1, 12))
        return false;
    for (int i = 0; i < 4; i++)
        if (!TextOk(&d->texts[i]))
            return false;

    OvBlocked *b = &l->blocked;
    if (!Between(b->width, 1, OVERLAY_SCREEN_W) || !Between(b->lineH, 1, 64))
        return false;

    OvBanner *n = &l->banner;
    if (!Between(n->right, 0, OVERLAY_SCREEN_W) || !Between(n->titleY, -8, OVERLAY_BANNER_H) ||
        !Between(n->textY, -8, OVERLAY_BANNER_H))
        return false;
    return true;
}
