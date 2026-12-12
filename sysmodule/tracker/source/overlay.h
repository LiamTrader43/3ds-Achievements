#ifndef OVERLAY_H
#define OVERLAY_H

#include <3ds.h>

#include "overlay_theme.h"

typedef struct
{
    u8 r, g, b;
} Rgb;

// One thing to draw on a full screen, the first of these it has: a picture of the theme's look
// (image: Overlay_SetLook's pack), a picture already in pixels (pixels), a 48x48 RGB565 icon in
// SMDH tile order (icon), text (a line from y, in font), else a filled rectangle. A rectangle with
// outline > 0 is only its outline, that many pixels wide; either is rounded at radius (edges
// smoothed). Items are drawn in order, later ones over earlier ones, each only between clipTop and
// clipBottom when those aren't both 0.
typedef struct
{
    s16         x;
    s16         y;              // may be above the screen; what's off it is clipped
    u16         width, height;  // rectangles; pixels; image: how wide it's drawn (0: its own width)
    Rgb         color;
    const char *text;
    const u16  *icon;
    u8          outline, radius;    // rectangles only
    u8          font;           // text: OV_FONT_*
    u8          capLeft, capRight;  // image drawn wider or narrower than it is: its ends, kept (the
                                // middle repeats)
    s16         clipTop, clipBottom;
    const OvImage *image;       // drawn with its top left (ox, oy) from (x, y)
    const u8   *pixels;         // width x height, r g b t each (overlay_theme.h), column by column;
                                // 4-byte aligned
    u32         tag;            // icon, pixels: which picture they hold, when their memory can be
                                // reused for another (0: never), so a redraw knows it changed
} OverlayItem;

#define OVERLAY_MAX_ITEMS   72      // menu.c's themed list takes 64 at most
#define OVERLAY_ICON_SIZE   48
#define OVERLAY_LINE_H      13      // a line of text: Inter, as in the app (app/source/font_inter.h)
#define OVERLAY_BANNER_W    304     // room for a line of text in the tracker's own banner

// The theme's look (look.c) to draw banners and text with from now on: its pictures and its fonts,
// and layout's banner. NULL: the tracker's own (Inter, its dark banner).
void    Overlay_SetLook(const OvPack *pack, const OverlayLayout *layout);

// How wide the banner's second line can be (the look's, or the tracker's own).
int     Overlay_BannerWidth(void);

// Pixel width of text (in font, OV_FONT_*: the look's, or Inter).
int     Overlay_TextWidth(const char *text);
int     Overlay_TextWidthIn(int font, const char *text);

// How many of text's first characters fit in width pixels.
int     Overlay_TextFit(const char *text, int width);
int     Overlay_TextFitIn(int font, const char *text, int width);

// Copies text cut to maxWidth pixels, ending in "..." if it was longer.
void    Overlay_Ellipsize(char *out, u32 capacity, const char *text, int maxWidth);
void    Overlay_EllipsizeIn(int font, char *out, u32 capacity, const char *text, int maxWidth);

// Shows a banner across the top of the bottom screen for about `milliseconds`:
// `title` on the first line, `text` on the second with `rightText` right-
// aligned (text is cut with "..." to fit). Drawn straight into whichever
// framebuffer is on screen (Luma's kernel backdoor), and redrawn whenever the
// game swaps buffers. Blocks while shown. The game's next frames replace it afterwards.
void    Overlay_Show(const char *title, const char *text, const char *rightText, u32 milliseconds);

// Has the next Overlay_Show call fn(arg) once, `milliseconds` after the banner goes up (on its
// thread, between its checks of the screen; the banner then stays up as much longer as fn took).
// That banner forgets it, called or not. For the screenshot (screenshot.h).
void    Overlay_AtMoment(u32 milliseconds, void (*fn)(void *), void *arg);

// Only inside such an fn: one of the banner's own checks, which puts it back in a buffer the game
// has just shown without it (a buffer new to the address registers is only checked the next time).
// For fn to keep the banner on screen while it works.
void    Overlay_Tick(void);

// A one-line summary of what the last Overlay_Show saw (timing, buffer swaps,
// whether the banner was restored before or after a frame was on screen).
void    Overlay_Stats(char *out, u32 size);

// The bottom screen's on-screen framebuffer (physical address), 0 if unknown.
u32     Overlay_Buffer(void);

// Replaces the whole bottom screen with black and the items (at most
// OVERLAY_MAX_ITEMS), opaque. Every pixel is written once with its final
// colour, so redrawing the same items shows no flicker. Meant for a paused
// game: a running one draws over it. Only the rows where the items differ
// from the last call's are drawn again (texts compared by their characters,
// pictures by pointer and tag), unless the screen's buffer changed or
// Overlay_ForgetScreen was called since.
void    Overlay_DrawScreen(const OverlayItem *items, u32 count);

// The next Overlay_DrawScreen draws every row. release: also frees what's kept
// of the last screen (when the menu closes).
void    Overlay_ForgetScreen(bool release);

// The last Overlay_DrawScreen's times: drawing (in the kernel) and the cache flush
// after it, in microseconds, and how many rows it drew (0: nothing had changed).
void    Overlay_ScreenTimes(u32 *drawUs, u32 *flushUs, u32 *rows);

#endif
