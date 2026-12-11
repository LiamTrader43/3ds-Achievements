#ifndef PLAYED_H
#define PLAYED_H

// When a game was last played: the tracker writes it to the game's folder each time a game with
// achievements starts, and the app shows the most recently played games first (its Home).
// Shared by the tracker (main.c) and the app (ui.c).
//
// The file holds one number and a newline: the seconds since 1970-01-01 by the 3DS's clock (which
// is local time, not UTC), as libctru's archive_getmtime gives a file's time, so the two can be
// compared. A time outside PLAYED_EARLIEST..PLAYED_LATEST means the clock wasn't set: not written.
#define PLAYED_FILE         "played.txt"
#define PLAYED_EARLIEST     1293840000ULL       // 2011-01-01 (the 3DS came out)
#define PLAYED_LATEST       4102444800ULL       // 2100-01-01 (the 3DS's clock stops at 2099)
#define PLAYED_FROM_1900    2208988800ULL       // osGetTime() counts from 1900-01-01

#endif
