// Sound effects in games: see sfx.h and sound_file.h.
#include "sfx.h"

#include <string.h>

#include "heap.h"

#define CHANNELS        4           // sounds that can play at once (quick presses overlap)
#define ALIGN           32          // each sound starts on a cache line
#define LONGEST_WAIT_MS 3000        // Sfx_Load waits at most this long for the last sounds to end
#define END_MARGIN_MS   50          // a sound counts as playing a little past its length
#define NONE            0xFFFFFFFFu

static void (*s_log)(const char *format, ...);

static u32  s_block, s_blockSize;   // the linear block holding the sounds; 0: none
static bool s_csnd;                 // CSND is open
static u32  s_rate;
static u32  s_at[SFX_COUNT];        // where each sound is in the block, or NONE
static u32  s_bytes[SFX_COUNT];
static u32  s_asked;                // the sounds the last Sfx_Load asked for (bits), loaded or not
static int  s_channel[CHANNELS], s_channels;
static u64  s_channelEnds[CHANNELS];// ms: when each channel's sound is done
static int  s_next;                 // the channel used longest ago
static u64  s_endsAt;               // ms: when every sound started is done
static bool s_releasing;
static char s_lastSet[sizeof(((SoundFileHeader *)0)->set) + 1];    // the set last logged

#define LOG(...)    do { if (s_log != NULL) s_log(__VA_ARGS__); } while (0)

void Sfx_SetLog(void (*log)(const char *format, ...))
{
    s_log = log;
}

static u32 PageRound(u32 bytes)
{
    return (bytes + 0xFFF) & ~0xFFFu;
}

static void Free(void)
{
    if (s_csnd)
        csndExit();
    s_csnd = false;
    if (s_blockSize != 0)
    {
        u32 unused;
        Result res = svcControlMemory(&unused, s_block, 0, s_blockSize, MEMOP_FREE, 0);
        if (R_FAILED(res))
            LOG("sound: freeing %08lX: %08lX", (unsigned long)s_block, res);
    }
    s_block = s_blockSize = 0;
    s_releasing = false;
    s_channels = 0;
    s_asked = 0;
    s_endsAt = 0;
    for (int i = 0; i < SFX_COUNT; i++)
        s_at[i] = NONE;
}

// What's playing finishes (up to LONGEST_WAIT_MS), then everything is freed.
static void Finish(void)
{
    u64 now = osGetTime();
    if (s_endsAt > now)
    {
        u64 wait = s_endsAt - now;
        svcSleepThread((wait < LONGEST_WAIT_MS ? wait : LONGEST_WAIT_MS) * 1000000LL);
    }
    Free();
}

bool Sfx_Load(const SfxId *ids, int count, const char *why)
{
    u32 asked = 0;
    for (int i = 0; i < count; i++)
        if ((unsigned)ids[i] < SFX_COUNT)
            asked |= 1u << ids[i];
    if (s_blockSize != 0 && (asked & ~s_asked) == 0)
    {
        s_releasing = false;            // these again: keep them
        return true;
    }
    if (s_blockSize != 0 || s_csnd)
        Finish();
    if (asked == 0)
        return false;

    // No file: sounds are off (or the app is from before sounds in games).
    Handle  file;
    u64     size = 0;
    if (R_FAILED(FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                         fsMakePath(PATH_ASCII, SOUND_FILE), FS_OPEN_READ, 0)))
        return false;

    SoundFileHeader header;
    SoundFileEntry  entries[SFX_COUNT];
    u32             read = 0, listed = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &size)) && size <= 0x7FFFFFFF
              && R_SUCCEEDED(FSFILE_Read(file, &read, 0, &header, sizeof(header))) && read == sizeof(header)
              && header.magic == SOUND_FILE_MAGIC && header.format == SOUND_FILE_FORMAT
              && header.rate >= 4000 && header.rate <= 48000;
    if (ok)
    {
        listed = header.count < SFX_COUNT ? header.count : SFX_COUNT;
        ok = listed == 0 || (R_SUCCEEDED(FSFILE_Read(file, &read, sizeof(header), entries, listed * sizeof(entries[0])))
                             && read == listed * sizeof(entries[0]));
    }
    if (!ok)
    {
        FSFILE_Close(file);
        LOG("sound: %s: %s isn't a sound file this tracker can read", why, SOUND_FILE);
        return false;
    }

    // Where each goes in the block: the ones asked for first come first, and one that would
    // leave too little memory is left out (a later, shorter one may still fit).
    u32  at[SFX_COUNT], bytes[SFX_COUNT], total = 0, room = Heap_SystemFree();
    bool tight = false, damaged = false;
    for (int i = 0; i < SFX_COUNT; i++)
        at[i] = NONE;
    for (int i = 0; i < count; i++)
    {
        SfxId id = ids[i];
        if ((unsigned)id >= SFX_COUNT || at[id] != NONE || id >= (SfxId)listed || entries[id].samples == 0)
            continue;
        const SoundFileEntry *e = &entries[id];
        if (e->samples > SOUND_FILE_MOST_SAMPLES || (e->offset & 1) || e->offset < sizeof(header)
            || e->offset > size || e->samples * 2 > size - e->offset)
        {
            damaged = true;
            continue;
        }
        u32 start = (total + ALIGN - 1) & ~(u32)(ALIGN - 1), end = start + e->samples * 2;
        if (PageRound(end) + HEAP_RESERVE > room)
        {
            tight = true;
            continue;
        }
        at[id] = start;
        bytes[id] = e->samples * 2;
        total = end;
    }
    if (damaged)
        LOG("sound: %s: a sound in %s is damaged, left out", why, SOUND_FILE);
    if (total == 0)
    {
        FSFILE_Close(file);
        if (tight)
            LOG("sound: %s: not enough memory (%lu KB free)", why, (unsigned long)(room / 1024));
        return false;
    }

    u32     blockSize = PageRound(total), block = 0;
    Result  res = svcControlMemory(&block, 0, 0, blockSize, MEMOP_ALLOC_LINEAR, MEMPERM_READ | MEMPERM_WRITE);
    if (R_FAILED(res))
    {
        FSFILE_Close(file);
        LOG("sound: %s: linear memory %08lX (%lu KB, %lu KB free)", why, res, (unsigned long)(blockSize / 1024),
            (unsigned long)(room / 1024));
        return false;
    }
    s_block = block;
    s_blockSize = blockSize;
    s_asked = asked;

    // FS writes the sounds straight to memory: nothing of the block may be left in the cache.
    CSND_FlushDataCache((void *)block, blockSize);
    int loaded = 0;
    for (int id = 0; id < SFX_COUNT; id++)
    {
        s_at[id] = NONE;
        if (at[id] == NONE)
            continue;
        if (R_SUCCEEDED(FSFILE_Read(file, &read, entries[id].offset, (void *)(block + at[id]), bytes[id]))
            && read == bytes[id])
        {
            s_at[id] = at[id];
            s_bytes[id] = bytes[id];
            loaded++;
        }
    }
    FSFILE_Close(file);
    CSND_FlushDataCache((void *)block, blockSize);
    if (loaded == 0)
    {
        LOG("sound: %s: couldn't read %s", why, SOUND_FILE);
        Free();
        return false;
    }

    srvSetBlockingPolicy(true);         // csnd:SND not there or its port full: don't wait
    res = csndInit();
    srvSetBlockingPolicy(false);
    if (R_FAILED(res))
    {
        LOG("sound: %s: CSND %08lX", why, res);
        Free();
        return false;
    }
    s_csnd = true;

    // Its own channels first (0-7 are the DSP's on most systems), then any left.
    s_channels = 0;
    for (int c = 8; c < CSND_NUM_CHANNELS && s_channels < CHANNELS; c++)
        if (csndChannels & BIT(c))
            s_channel[s_channels++] = c;
    for (int c = 0; c < 8 && s_channels < CHANNELS; c++)
        if (csndChannels & BIT(c))
            s_channel[s_channels++] = c;
    if (s_channels == 0)
    {
        LOG("sound: %s: no free sound channel (%08lX)", why, (unsigned long)csndChannels);
        Free();
        return false;
    }
    for (int c = 0; c < CHANNELS; c++)
        s_channelEnds[c] = 0;
    s_next = 0;
    s_rate = header.rate;
    s_releasing = false;

    char set[sizeof(s_lastSet)];
    memcpy(set, header.set, sizeof(header.set));
    set[sizeof(header.set)] = '\0';
    if (strcmp(set, s_lastSet) != 0 || tight)
    {
        strcpy(s_lastSet, set);
        LOG("sound: the app's %s sounds (%s: %d loaded, %lu KB, %lu KB free before%s)", set, why, loaded,
            (unsigned long)(blockSize / 1024), (unsigned long)(room / 1024), tight ? "; some left out: memory" : "");
    }
    return true;
}

bool Sfx_Play(SfxId id)
{
    if (!s_csnd || (unsigned)id >= SFX_COUNT || s_at[id] == NONE)
        return false;

    // The first channel that's done, else the one used longest ago.
    u64 now = osGetTime();
    int pick = s_next;
    for (int i = 0; i < s_channels; i++)
    {
        int c = (s_next + i) % s_channels;
        if (s_channelEnds[c] <= now)
        {
            pick = c;
            break;
        }
    }
    s_next = (pick + 1) % s_channels;

    void   *data = (void *)(s_block + s_at[id]);
    Result  res = csndPlaySound(s_channel[pick], SOUND_FORMAT_16BIT | SOUND_ONE_SHOT, s_rate, 1.0f, 0.0f, data, data,
                                s_bytes[id]);
    if (R_FAILED(res) || res == 1)      // 1: not one of its channels
        return false;
    u64 ends = now + (u64)(s_bytes[id] / 2) * 1000 / s_rate + END_MARGIN_MS;
    s_channelEnds[pick] = ends;
    if (ends > s_endsAt)
        s_endsAt = ends;
    return true;
}

void Sfx_Release(void)
{
    if (s_blockSize == 0 && !s_csnd)
        return;
    s_releasing = true;
    Sfx_Poll();
}

void Sfx_Poll(void)
{
    if (s_releasing && osGetTime() >= s_endsAt)
        Free();
}

void Sfx_Stop(void)
{
    if (s_blockSize != 0 || s_csnd)
        Free();
}
