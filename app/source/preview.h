// Pictures of the themes: what each looks like, for the store and the settings' theme list.
//
// A preview is a PNG of the theme's top screen, PREVIEW_W x PREVIEW_H, 8-bit RGB (or RGBA, whose
// alpha is ignored), not interlaced. The ones for themes in the store are the store's files
// /achievements/store/<theme>.png (made with tools/store_preview.py, downloaded like the themes);
// an add-on can also have one beside it in /achievements/themes; the themes that come with the app
// have theirs built in (data/preview_<theme>.png).
#pragma once

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>

#define PREVIEW_W           400
#define PREVIEW_H           240
#define PREVIEW_FILE_MOST   (256 * 1024)    // the biggest preview file read (the updater's store limit)

// Decodes a preview PNG into rgb (PREVIEW_W x PREVIEW_H x 3 bytes, rows top to bottom). False if
// it isn't one (another size or kind of PNG, damaged).
bool Preview_Decode(const u8 *png, size_t size, u8 *rgb);

// The theme's picture (PREVIEW_W x PREVIEW_H RGB), or NULL if it has none or it can't be read. Kept
// for a while (the last few asked for), so asking again is cheap.
const u8 *Preview_Get(const char *theme);

// A 48x48 icon (RGB565 in 8x8 tiles, like a game's) from the left of the theme's picture, for a
// list; NULL if it has none.
const u16 *Preview_Icon(const char *theme);

// Draws the theme's picture at (x, y), made smaller to w x h (at most PREVIEW_W x PREVIEW_H). False
// (nothing drawn) if it has none.
bool Preview_Draw(gfxScreen_t screen, const char *theme, int x, int y, int w, int h);

// Forgets what was read: call when the store's files have changed.
void Preview_Forget(void);
