#ifndef OVERLAY_MAKE_H
#define OVERLAY_MAKE_H

#include <3ds.h>

// The theme in use's look in games for the tracker (overlay_theme.h): its pieces drawn with its own
// drawing (theme.h: ThemeOverlay) into /achievements/overlay.bin. Call it after the theme's reset
// (where a theme says how it looks), then reset the theme again (drawing the pieces leaves its own
// pictures of the bottom screen out of date).

// Makes the file again if the theme, its file or the app changed since it was made (or it's
// missing); removes it when the theme doesn't say how it looks in games.
void    OverlayMake_Update(void);

// The file for the theme in use, made now into memory (malloc'd; *size its bytes), or NULL if the
// theme doesn't say how it looks in games (or there's no memory). key: written into its header.
u8     *OverlayMake_Build(u32 key, u32 *size);

#endif
