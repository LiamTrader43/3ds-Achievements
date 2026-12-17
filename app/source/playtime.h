#ifndef PLAYTIME_H
#define PLAYTIME_H

// How long each game has been played, from the 3DS's own play log: PTM keeps every launch, exit,
// suspend to the HOME Menu, lid close and open, shutdown and clock change, each with the minute it
// happened (its PlayHistory, read through the ptm:plays service), and the Activity Log counts its
// play times from it. A game counts while it's in front: not while it waits suspended behind the
// HOME Menu, nor while the lid is closed.
//
// The log keeps only its last 73,000 events, so what has been counted is kept in
// /achievements/playtime.txt (PLAYTIME_FILE) and each opening of the app adds only the events
// logged since; play from before the oldest event the log still had the first time isn't known.
// /achievements/playtime.log says what was read and counted.

#include <3ds.h>

#ifndef PLAYTIME_FILE                       // (a PC test can put them elsewhere)
#define PLAYTIME_FILE   "/achievements/playtime.txt"
#define PLAYTIME_LOG    "/achievements/playtime.log"
#endif

// One event of the log, as PTM gives it (libctru's PtmPlayEvent): the title, then the event's
// type in the low 4 bits and the minute (since 2000-01-01, by the 3DS's clock) above them.
typedef struct
{
    u32 tidHigh, tidLow;
    u32 info;
} PlayEvent;

#define PLAY_EVENT_TYPE(e)      ((e).info & 0xF)
#define PLAY_EVENT_MINUTE(e)    ((e).info >> 4)

// Reads the log, adds what's new to the play times kept and saves them. Call it once when the app
// opens (it reads the whole log the first time, ~880 KB at most; afterwards only its end). False
// if the log couldn't be read (the times kept so far are still there).
bool PlayTime_Update(void);

// True once play times are known: the log was read now or before.
bool PlayTime_Known(void);

// The titles counted, for summing a game's releases: title i's ID, minutes, launches and last
// minute in front (i < PlayTime_Count()).
int  PlayTime_Count(void);
void PlayTime_At(int i, u64 *titleId, u32 *minutes, u32 *launches, u32 *lastMinute);

// Seconds since 1970 for a minute of the log (both by the 3DS's clock, like played.txt).
#define PLAYTIME_SECONDS(minute)    ((u64)(minute) * 60 + 946684800ull)

#endif
