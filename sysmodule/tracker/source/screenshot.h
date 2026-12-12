#ifndef SCREENSHOT_H
#define SCREENSHOT_H

// Screenshots when an achievement unlocks (the app's Screenshots setting): the same files as
// Luma's own (Rosalina's "Take screenshot"), in /luma/screenshots on the SD card. See screenshot.c.

#include <3ds/types.h>

#include "screenshot_files.h"

// True while the setting is on (SCREENSHOT_FLAG_PATH exists).
bool    Screenshot_Wanted(void);

// Copies what both screens show now, with the game going on, and starts writing the files on a
// thread of its own. Called while the banner is up (Overlay_AtMoment), with tick: one of the
// banner's checks (Overlay_Tick), which keeps it on the bottom screen meanwhile. Only when there
// isn't memory to hold the copies (heap.h's reserve) is the game paused instead, while the files
// are written a piece at a time. A screenshot not reported yet is written first.
void    Screenshot_Take(Handle game, void (*tick)(void));

// Once the last screenshot's files are written: frees what it held, says what happened in out
// (for the log) and returns true. False if none was taken since the last call, or (without wait)
// it's still being written. With wait, waits for it (or writes it now, if no thread could be
// started for it).
bool    Screenshot_Report(char *out, u32 size, bool wait);

#endif
