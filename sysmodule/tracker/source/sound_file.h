#ifndef SOUND_FILE_H
#define SOUND_FILE_H

#include <stdint.h>

// Sound effects in games, shared by the app and the tracker. The app (app/source/sound.c) saves
// the sounds of the set chosen in its Sounds setting to SOUND_FILE, and the tracker (sfx.c) plays
// them on its banners and in the in-game list. No file (sounds off, or an app from before this):
// no sound in games.
//
// The file: a SoundFileHeader, `count` SoundFileEntry (one per SfxId, in order), then the
// sounds, each 16-bit signed mono little-endian PCM at `rate` samples per second. A later format
// may list more sounds after these: a reader takes the ones it knows. Everything after the
// header is the app's: the tracker only reads the sounds it plays, at their offsets.

#define SOUND_FILE              "/achievements/tracker_sounds.bin"
#define SOUND_FILE_MAGIC        0x53543341u     // "A3TS" as a little-endian u32
#define SOUND_FILE_FORMAT       1
#define SOUND_FILE_MOST_SAMPLES (4 * 32768)     // a longer sound isn't played (memory)

// The sounds the tracker plays, and the app's sound each one is (app/source/sounds.h).
typedef enum
{
    SFX_TICK,           // SOUND_TICK: the list's selection moves
    SFX_BUMP,           // SOUND_BUMP: already at the first or last
    SFX_SELECT,         // SOUND_SELECT: the menu opens, an achievement shown in full
    SFX_BACK,           // SOUND_BACK: back to the list, the menu closes
    SFX_NOTICE,         // SOUND_NOTICE: the start banner, a part of an achievement done
    SFX_ERROR,          // SOUND_ERROR: achievements off (start banner, the menu's notice)
    SFX_SAVED,          // SOUND_SAVED: an achievement unlocked
    SFX_COMPLETE,       // SOUND_COMPLETE: the game's last achievement unlocked
    SFX_COUNT
} SfxId;

typedef struct
{
    uint32_t    magic;          // SOUND_FILE_MAGIC
    uint32_t    format;         // SOUND_FILE_FORMAT
    uint32_t    rate;           // samples per second
    uint32_t    count;          // entries after the header
    char        set[16];        // the app's set id ("air"), 0-padded
    uint32_t    checksum;       // CRC-32 of the sounds (the app's, to see the file is up to date)
    uint32_t    reserved;       // 0
} SoundFileHeader;              // 40 bytes

typedef struct
{
    uint32_t    offset;         // from the file's start, in bytes (even)
    uint32_t    samples;        // 0: none
} SoundFileEntry;

_Static_assert(sizeof(SoundFileHeader) == 40, "SoundFileHeader is 40 bytes");
_Static_assert(sizeof(SoundFileEntry) == 8, "SoundFileEntry is 8 bytes");

#endif
