#ifndef OVERLAY_THEME_H
#define OVERLAY_THEME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "chars.h"

// The look of the theme in use, for the tracker's banner and its in-game list: shared by the app
// and the tracker. The app (app/source/overlay_make.c) draws the theme's pieces with the theme's
// own drawing (theme.h: ThemeOverlay) and writes them to OVERLAY_THEME_FILE with where everything
// goes (OverlayLayout); the tracker (overlay_theme.c) reads it when a banner shows or the list
// opens, draws its text and pictures into it, and frees it again. No file (an app from before
// this, or a theme that doesn't say how it looks in games), or one it can't use: the tracker's
// own look.
//
// The file: an OverlayThemeHeader, the OverlayLayout, then two packs, each read on its own: the
// banner's (what a banner needs) and the menu's (the list, an achievement in full, the "not
// loaded" screen). A pack: an OvPackHeader, its fonts, its pictures. Every offset in a pack is
// from the pack's start; all numbers little-endian.
//
// Pictures are stored by columns, as framebuffers are: each column of a picture is a run of
// OVERLAY_SEGMENT_ROWS-pixel segments, top to bottom, the last one cut to the picture's height.
// A pack keeps every different segment once (segments), every different run of segment numbers
// once (columns), and each picture is one number per column: where its run starts in columns. A
// pixel is 4 bytes: red, green, blue, already multiplied by how much it covers, then t, how much
// of what's under it shows through (0 = none: it's opaque, 255 = all: it isn't there). Drawn over
// a colour u, it's rgb + u * t / 255.

#define OVERLAY_THEME_FILE      "/achievements/overlay.bin"
#define OVERLAY_THEME_MAGIC     0x564F3341u     // "A3OV"
#define OVERLAY_THEME_FORMAT    2               // 2: fonts have accented letters (chars.h)
#define OVERLAY_THEME_MOST      (192 * 1024)    // a bigger file isn't read
#define OVERLAY_SEGMENT_ROWS    8
#define OVERLAY_SCREEN_W        320
#define OVERLAY_SCREEN_H        240
#define OVERLAY_BANNER_H        30              // the banner: the bottom screen's top rows
#define OVERLAY_GLYPHS          CHARS_GLYPHS    // which is which: Chars_Glyph

typedef struct
{
    uint8_t r, g, b, a;                         // a: unused (0)
} OvColor;

enum { OV_LEFT, OV_RIGHT, OV_CENTRE };          // what an x is: a left edge, a right edge, a middle
enum { OV_FONT_SMALL, OV_FONT_LARGE, OV_FONTS };    // the theme's text at scale 1, and at scale 2

// What an OvText shows: its %1 and %2.
enum
{
    OV_SHOW_NONE,           // nothing (an empty slot)
    OV_SHOW_UNLOCKED,       // achievements unlocked, of how many
    OV_SHOW_POINTS,         // points earned, of how many
    OV_SHOW_POSITION,       // the selected achievement, of how many
};

// A line the tracker writes with a number or two in it ("19/105 unlocked", "5 / 97").
typedef struct
{
    char        format[24];     // its text: %1 and %2 are its numbers
    uint8_t     show;           // OV_SHOW_*
    uint8_t     align;          // OV_LEFT...: x is its left edge, right edge or middle
    uint8_t     font;           // OV_FONT_*
    uint8_t     joinNext;       // the next one follows it on the same line, and the two are aligned
                                // as one (System Settings' "5/97": a large "5", then "/97")
    int16_t     x, y;           // y: the top of its line
    int16_t     joinDy;         // the next one's line, this much lower than this one's
    int16_t     pad;
    OvColor     color;
    OvColor     complete;       // instead, once every achievement is unlocked
} OvText;

// Badges: a label in a picture stretched to it (its left and right ends kept, the middle repeated),
// or the label alone when its picture is missing.
enum
{
    OV_BADGE_POINTS,            // an unlocked achievement's points ("3 pts")
    OV_BADGE_POINTS_LOCKED,     // a locked one's
    OV_BADGE_PROGRESS,          // parts done, or measured progress ("3/6")
    OV_BADGE_MISSABLE,          // "Missable" on a locked achievement
    OV_BADGE_MISSABLE_DONE,     // in full, on an unlocked one
    OV_BADGE_UNLOCKED,          // in full: "Unlocked"
    OV_BADGE_LOCKED,            // and "Locked"
    OV_BADGES
};

typedef struct
{
    uint8_t     padLeft, padRight;  // from the label to the badge's ends
    int8_t      textDy;             // the label's line, from the badge's top
    uint8_t     capLeft, capRight;  // the picture's ends, kept as they are (the app works these out)
    uint8_t     drawnW;             // the badge's width when its picture was drawn (a badge w wide
                                    // takes the picture w - drawnW columns wider)
    uint8_t     pad[2];
    OvColor     text;
} OvBadge;

// The list's progress bar, between two of its texts (both left of it and right of it).
typedef struct
{
    int16_t     y, h, radius, gap;  // h 0: none
    uint8_t     leftText, rightText;    // indexes into the list's texts
    uint8_t     pad[2];
    OvColor     track, fill, full;  // full: once every achievement is unlocked
} OvBar;

// The list's scrollbar: a thumb in a track, h tall.
typedef struct
{
    int16_t     x, y, w, h, radius; // w 0: none
    int16_t     minThumb;
    uint8_t     always;             // the track shows when everything fits too, full in the thumb's colour
    uint8_t     pad[3];
    OvColor     track, thumb;
} OvScroll;

// The list: a row per achievement, scrolled by pixels.
typedef struct
{
    int16_t     top, pitch, height; // the first row's top unscrolled, rows apart, a row's height
    int16_t     view;               // the list's height: rows = view / pitch whole ones (paging, the
                                    // scroll that keeps the selected one shown), as the app scrolls it
    int16_t     clipTop, clipBottom;    // rows show between these
    int16_t     iconX, iconY, iconSize; // from a row's top
    int16_t     nameX, nameY, nameGap;  // the name: cut to end nameGap before the badges
    int16_t     badgeRight, badgeY, badgeGap;   // the points badge's right edge (screen), its top (from
                                    // the row's), the gap from each badge to the next on its left
    int16_t     descX, descY, descWidth, descLineH, descLines;  // 1 line: cut with "...", more: wrapped
    int16_t     emptyX, emptyY;     // "No achievements for this game."
    uint8_t     emptyAlign;
    uint8_t     pad[3];
    OvColor     nameOn, nameOff, descOn, descOff, empty;
    char        pointsFormat[12];   // a badge's points: "%1 pts"
    OvText      texts[4];
    OvBar       bar;
    OvScroll    scroll;
} OvList;

// An achievement in full.
typedef struct
{
    int16_t     iconX, iconY;       // 48 px
    int16_t     statusX, statusY;   // the Unlocked/Locked badge
    int16_t     missableRight, missableY;   // "Missable": right-aligned at missableRight, or (0) right
                                    // after the status badge, badgeGap from it
    int16_t     badgeGap;
    int16_t     pointsX, pointsY;   // "3 points"
    int16_t     nameX, nameY, nameWidth, nameLineH, nameLines;
    int16_t     descGap, descLineH; // the description, descGap under the name
    int16_t     partLines;          // with parts, the description gets at most this many lines
    int16_t     partsGap;           // the parts, this far under the description
    int16_t     bottom;             // text ends above this row
    int16_t     measuredRight, measuredY;   // measured progress: right-aligned there, or (0) under the
                                    // description
    int16_t     pad;
    OvColor     nameOn, nameOff, desc, pointsOn, pointsOff, partsHeading, partDone, partOpen, measured;
    char        pointsFormat[16];   // "%1 points"
    OvText      texts[4];
} OvDetails;

// "Achievements aren't loaded", why and what to do, centred on the screen.
typedef struct
{
    int16_t     iconY;              // the locked trophy (< 0: none)
    int16_t     titleY, textY, width, lineH, gap;   // gap: between why and what to do
    OvColor     title, text;
} OvBlocked;

// The banner: a title, then a line with something right-aligned on it ("Wish Upon a Star  20/105").
typedef struct
{
    int16_t     titleX, titleY, textX, textY, right, gap;   // right: the right-aligned text's right edge;
                                    // the line is cut gap before it
    OvColor     title, text, rightText;
} OvBanner;

typedef struct
{
    uint32_t    size;               // sizeof(OverlayLayout): a file of another layout isn't used
    int16_t     lineH[OV_FONTS];    // each font's line
    OvList      list;
    OvDetails   details;
    OvBlocked   blocked;
    OvBanner    banner;
    OvBadge     badges[OV_BADGES];
} OverlayLayout;

// The pictures, by what they are (a pack's table has OV_IMAGES entries; one that's w 0 isn't there).
enum
{
    OV_IMAGE_LIST,              // the list's screen without its rows and what changes: opaque
    OV_IMAGE_DETAILS,           // an achievement in full, without it: opaque
    OV_IMAGE_BLOCKED,           // the "not loaded" screen without its text: opaque
    OV_IMAGE_ROW,               // a row without its contents, placed at its top's row
    OV_IMAGE_ROW_SELECTED,
    OV_IMAGE_BANNER,            // across the screen's top OVERLAY_BANNER_H rows, over the game
    OV_IMAGE_BADGE,             // OV_IMAGE_BADGE + OV_BADGE_*: a badge, placed at its top left
    OV_IMAGES = OV_IMAGE_BADGE + OV_BADGES
};

typedef struct
{
    int16_t     ox, oy;             // where its top left goes, from where it's placed
    uint16_t    w, h;
    uint32_t    xmap;               // offset of w uint16_t: where each column's run starts in columns
} OvImage;

// A font: OVERLAY_GLYPHS of these (font_inter.h's FontGlyph), then the glyphs' pictures (one byte a
// pixel, rows top to bottom): glyph c's is w x h from off.
typedef struct
{
    int8_t      x, y;               // its picture, from the pen and the line's top
    uint8_t     w, h;
    uint16_t    adv64;              // how far the pen moves, in 1/64 pixels
    uint16_t    off;
} OvGlyph;

typedef struct
{
    uint32_t    font[OV_FONTS];     // offsets (0: none)
    uint32_t    fontBytes[OV_FONTS];    // each one's pictures' bytes
    uint32_t    images;             // offset of OV_IMAGES OvImage
    uint32_t    columns, columnCount;   // uint16_t: segment numbers
    uint32_t    segments, segmentCount; // OVERLAY_SEGMENT_ROWS * 4 bytes each
} OvPackHeader;

typedef struct
{
    uint32_t    offset, size;       // from the file's start
} OvPackPlace;

typedef struct
{
    uint32_t    magic;              // OVERLAY_THEME_MAGIC
    uint32_t    format;             // OVERLAY_THEME_FORMAT
    char        theme[16];          // the theme's id
    uint32_t    key;                // what it was made from (the app's, so it knows when to make it again)
    uint32_t    layoutSize;         // sizeof(OverlayLayout), right after this header
    OvPackPlace banner, menu;
} OverlayThemeHeader;

// ---- Reading (overlay_theme.c: plain C, no files)

// A pack checked and ready to draw from: every picture's columns and segments, and every glyph,
// are inside it.
typedef struct
{
    const uint8_t      *bytes;
    uint32_t            size;
    const OvImage      *images;             // OV_IMAGES (w 0: not there)
    const uint16_t     *columns;
    uint32_t            columnCount;
    const uint8_t      *segments;
    uint32_t            segmentCount;
    const OvGlyph      *glyphs[OV_FONTS];   // NULL: no such font
    const uint8_t      *alpha[OV_FONTS];
    int                 minX[OV_FONTS];     // leftmost picture column of any glyph, from the pen
    int                 maxRight[OV_FONTS]; // past the rightmost, from the pen
} OvPack;

// Checks a pack (bytes, size: 4-byte aligned) and fills pack. False if anything in it points
// outside it.
bool    OvPack_Read(OvPack *pack, const uint8_t *bytes, uint32_t size);

// Checks a layout's numbers (and ends its texts). False if it can't be used.
bool    OvLayout_Check(OverlayLayout *layout);

// Picture img's pixel (x, y), both inside it: 4 bytes, r g b t.
static inline const uint8_t *OvPack_Pixel(const OvPack *pack, const OvImage *img, int x, int y)
{
    const uint16_t *xmap = (const uint16_t *)(pack->bytes + img->xmap);
    uint32_t seg = pack->columns[xmap[x] + (uint32_t)y / OVERLAY_SEGMENT_ROWS];
#ifdef OVERLAY_THEME_CHECK          // (a PC test: every lookup inside the pack)
    OVERLAY_THEME_CHECK(x >= 0 && x < img->w && y >= 0 && y < img->h && img->xmap + 2u * img->w <= pack->size &&
                        xmap[x] + (uint32_t)y / OVERLAY_SEGMENT_ROWS < pack->columnCount && seg < pack->segmentCount);
#endif
    return pack->segments + (seg * OVERLAY_SEGMENT_ROWS + (uint32_t)y % OVERLAY_SEGMENT_ROWS) * 4;
}

// Whether pack has picture image (OV_IMAGE_*).
static inline bool OvPack_Has(const OvPack *pack, int image)
{
    return pack != NULL && pack->images != NULL && image >= 0 && image < OV_IMAGES && pack->images[image].w > 0;
}

#endif
