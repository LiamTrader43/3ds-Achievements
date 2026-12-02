#ifndef SFX_H
#define SFX_H

#include <3ds.h>

#include "sound_file.h"

// Sound effects in games: the set chosen in the app's Sounds setting (sound_file.h), played
// through CSND, the sound hardware's own channels (a running game owns the DSP the app uses).
//
// Sounds are in memory only while they're needed: Sfx_Load reads them into a linear block (the
// sound hardware reads physical memory) and opens CSND before a banner or the menu, Sfx_Release
// after it; what's still playing then finishes, and Sfx_Poll (every poll) frees it. No file
// (sounds off), too little memory (heap.h's HEAP_RESERVE stays free) or CSND in use by the game
// just means no sound. Failures are logged ("sound:" lines).

void    Sfx_SetLog(void (*log)(const char *format, ...));

// Loads these sounds (`why` names it in the log). If memory is short, the ones listed first are
// loaded first. Keeps what's loaded if it has them all; else what's playing finishes first.
// False: none could be.
bool    Sfx_Load(const SfxId *ids, int count, const char *why);

// Starts one of the sounds loaded (several can play at once). False if it isn't loaded.
bool    Sfx_Play(SfxId id);

void    Sfx_Release(void);      // done with them: freed once nothing's playing (Sfx_Poll)
void    Sfx_Poll(void);
void    Sfx_Stop(void);         // freed now, even if a sound is playing (the tracker is stopping)

#endif
