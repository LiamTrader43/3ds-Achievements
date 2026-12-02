#ifndef LOOK_H
#define LOOK_H

#include <3ds.h>

#include "overlay_theme.h"

// The theme's look in games, from the app's OVERLAY_THEME_FILE (overlay_theme.h): read when a banner
// shows (its pack) or the list opens (the menu's), freed again afterwards, so it takes no memory the
// rest of the time.
typedef struct
{
    void           *memory;
    OverlayLayout  *layout;
    OvPack          pack;
} Look;

// Reads the layout and one pack (menu: the list's, else the banner's). False if there's no file or
// it can't be used (why: what was wrong, for the log), and then look is empty.
bool    Look_Load(Look *look, bool menu, const char **why);

// Frees it (an empty one too).
void    Look_Free(Look *look);

#endif
