// Background achievement tracker: a sysmodule loaded by Luma3DS from
// /luma/sysmodules/0004013000AC4102.cxi, started by the app, or with the console when
// the app's "Start with the console" is on (autostart_files.h).
//
// Every 100 ms it finds the running game, loads that game's definitions when
// the game changes, and checks them by mapping the game's memory with Luma's
// svcMapProcessMemoryEx. Unlocks are saved to the progress file, with a
// banner on the bottom screen (overlay.c; more than 3 at once share one). A few seconds after a game starts,
// a banner shows its progress (or that it has no achievements).
// R + A + Left (or the buttons chosen in the app: hotkey.h) pauses the game and shows the achievement list (menu.c).
// Banners and the list play the sounds chosen in the app (sfx.h). With the app's Screenshots setting on, each
// unlock banner is saved with both screens, as Luma's own screenshots (screenshot.h).

#include <3ds.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achievements.h"
#include "autostart_files.h"
#include "chars.h"
#include "gamemem.h"
#include "heap.h"
#include "hotkey.h"
#include "look.h"
#include "menu.h"
#include "overlay.h"
#include "played.h"
#include "screenshot.h"
#include "sfx.h"

#define POLL_NS             (100 * 1000 * 1000LL)
#define LOG_PATH            "/achievements/tracker.log"
#define NOTIF_TERMINATE     0x100           // PM asks sysmodules to exit (shutdown)
Result svcControlService(u32 op, Handle *out, const char *name);
#define PROCESS_NAME        0x10000         // Luma svcGetProcessInfo extensions
#define PROCESS_TITLE_ID    0x10001
#define BANNER_MS           6000
#define BANNERS_EACH        3               // unlocks in one poll that still get a banner each; more share one
#define SHOT_AT_MS          0               // into an unlock banner: its screenshot (as soon as it's up)
#define APP_TITLE_ID        0x000400000AC41000ULL   // the Achievements app, when installed as a CIA
#define LUMA_PATCHGAMES_BIT 2                       // in Luma's config (loader: singleOptions PATCHGAMES)
#define ALLOW_PATCHED_PATH  "/achievements/allow_patched"   // exists while the app's setting is on
#define LIGHT_RED           255             // gold on the notification light
#define LIGHT_GREEN         150
#define LIGHT_BLUE          10
#define START_DELAY_MS      5000            // after a game launches, before its start banner
#define START_BANNER_MS     5000
#define SMDH_SIZE           0x36C0

extern char *fake_heap_start, *fake_heap_end;
extern u32 __ctru_heap, __ctru_heap_size, __ctru_linear_heap, __ctru_linear_heap_size;
extern u32 __stacksize__;       // libctru: the main thread's stack (32 KB), at the start of the heap area

static Handle   g_game;
static char     g_gameTitle[65];

// Diagnostics the starter reads straight from this process's memory, so they
// work even when nothing can be written to the SD card. Find it by the magic.
typedef struct
{
    u32 magic[2];           // "ACHTSTAT"
    u32 stage;              // last start-up step reached (see STAGE_*)
    s32 srvResult;
    s32 fsResult;
    s32 lastFileResult;     // last FSUSER_OpenFileDirectly result
    u32 polls;
    u32 gameTitleLow;       // low half of the last running game's title ID
    s32 heapResult;         // svcControlMemory result for the stack's pages
    u32 heapSize;           // the stack's size if they were allocated (0 = none)
    u32 freeMemory;         // memory left for the system modules at start (Heap_SystemFree)
} TrackerStatus;

enum { STAGE_HEAPS_ENTERED = 1, STAGE_HEAPS, STAGE_SRV, STAGE_FS, STAGE_MAIN, STAGE_LOGGED, STAGE_POLLING, STAGE_GAME };

volatile TrackerStatus g_status = { { 0x54484341, 0x54415453 }, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

// Replaces libctru's default, which gives an app all the free memory in its region
// (a linear heap size of 0 means "everything left"); taking it all crashed the
// console. Only the main thread's stack, no heap yet (heap.c grows it when needed)
// and never a linear heap.
//
// libctru's initSystem moves the main thread's stack to the start of the heap area
// right after this returns ([fake_heap_start, + __stacksize__), 32 KB), and the heap
// starts after it; so those pages must be there. (The old fixed 256 KB heap held it.)
void __system_allocateHeaps(void)
{
    u32 address;

    g_status.stage = STAGE_HEAPS_ENTERED;
    g_status.freeMemory = Heap_SystemFree();
    g_status.heapResult = svcControlMemory(&address, HEAP_BASE, 0, __stacksize__, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE);
    g_status.heapSize = R_SUCCEEDED(g_status.heapResult) ? __stacksize__ : 0;

    __ctru_heap = HEAP_BASE;
    __ctru_heap_size = __stacksize__;
    __ctru_linear_heap = 0;
    __ctru_linear_heap_size = 0;
    fake_heap_start = (char *)HEAP_BASE;
    fake_heap_end = fake_heap_start + __stacksize__;

    mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
    g_status.stage = STAGE_HEAPS;
}

// A background module gets only what it needs: no applet or input services.
// (srvGetServiceHandle blocks forever on a service that isn't registered yet,
// so don't open optional services here.)
void __appInit(void)
{
    g_status.srvResult = srvInit();
    g_status.stage = STAGE_SRV;
    g_status.fsResult = fsInit();
    g_status.stage = STAGE_FS;
}

void __appExit(void)
{
    fsExit();
    srvExit();
}

//------------------------------------------------------------------------------
// Files
//------------------------------------------------------------------------------

static Result OpenSdFile(Handle *file, const char *path, u32 flags)
{
    Result res = FSUSER_OpenFileDirectly(file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                         fsMakePath(PATH_ASCII, path), flags, 0);
    g_status.lastFileResult = res;
    return res;
}

bool Platform_ReadFile(const char *path, char *buffer, uint32_t capacity, uint32_t *length)
{
    Handle  file;
    u64     size;
    u32     read = 0;

    if (R_FAILED(OpenSdFile(&file, path, FS_OPEN_READ)))
        return false;

    bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &size))
              && R_SUCCEEDED(FSFILE_Read(file, &read, 0, buffer, size < capacity ? (u32)size : capacity));
    FSFILE_Close(file);

    buffer[read] = '\0';
    *length = read;
    return ok;
}

bool Platform_AppendFile(const char *path, const char *text)
{
    Handle  file;
    u64     size;
    u32     written;

    if (R_FAILED(OpenSdFile(&file, path, FS_OPEN_READ | FS_OPEN_WRITE | FS_OPEN_CREATE)))
        return false;

    bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &size))
              && R_SUCCEEDED(FSFILE_Write(file, &written, size, text, strlen(text), FS_WRITE_FLUSH));
    FSFILE_Close(file);
    return ok;
}

bool Platform_WriteFile(const char *path, const char *text, uint32_t length)
{
    Handle  file;
    u32     written = 0;

    if (R_FAILED(OpenSdFile(&file, path, FS_OPEN_WRITE | FS_OPEN_CREATE)))
        return false;

    bool ok = R_SUCCEEDED(FSFILE_SetSize(file, length))
              && (length == 0 || R_SUCCEEDED(FSFILE_Write(file, &written, 0, text, length, FS_WRITE_FLUSH)))
              && written == length;
    FSFILE_Close(file);
    return ok;
}

static void Log(const char *format, ...)
{
    char    line[512];
    va_list args;

    int n = snprintf(line, sizeof(line), "[%llu] ", (unsigned long long)(osGetTime() / 1000));
    va_start(args, format);
    vsnprintf(line + n, sizeof(line) - n - 1, format, args);
    va_end(args);
    strcat(line, "\n");
    static char utf8[700];
    Chars_ToUtf8(utf8, sizeof(utf8), line);     // (names can have accents: chars.h)
    Platform_AppendFile(LOG_PATH, utf8);
}

// For diagnosing banner flicker on hardware (see Overlay_Stats).
static void LogBannerStats(void)
{
    char stats[440];
    Overlay_Stats(stats, sizeof(stats));
    Log("banner: %s", stats);
}

// The theme's look for banners (look.h, overlay_theme.h): read before a run of banners, freed after
// it. Why it couldn't be used is logged when that changes (not each banner).
static Look g_bannerLook;

static void BannerLookOn(void)
{
    static const char *lastWhy = "";
    const char *why = NULL;
    if (Look_Load(&g_bannerLook, false, &why))
        Overlay_SetLook(&g_bannerLook.pack, g_bannerLook.layout);
    if (why != lastWhy && (why == NULL || lastWhy == NULL || strcmp(why, lastWhy) != 0))
        Log("look: %s", why != NULL ? why : "the theme's");
    lastWhy = why;
}

static void BannerLookOff(void)
{
    Overlay_SetLook(NULL, NULL);
    Look_Free(&g_bannerLook);
}

//------------------------------------------------------------------------------
// Game memory and notifications
//------------------------------------------------------------------------------

// Game memory is read through gamemem.c (one mapping at a time, copied; see there).
#define STATS_POLLS     600     // one stats window: about a minute
#define STATS_EVERY     10      // a routine "poll:" line every 10 windows (~10 minutes)
#define MEASURED_SAVE_POLLS 600 // measured progress is written at most once a minute while a game runs

static u32 g_statsWindows;      // stats windows since the current game started

// Counts a poll, in windows of STATS_POLLS polls. Logs a window ("poll:" lines in
// tracker.log: how long checking took and how game memory was read; unlock banners
// come after the poll, so they don't count) when something went wrong in it (a skipped poll:
// memory that was readable couldn't be read; or a failed unmap), for the first
// window of a game, and every STATS_EVERY windows; so a normal session adds one
// line per ~10 minutes, not one a minute. Map calls count each range or page
// mapped, failed ones too (a few failed maps are normal: junk pointers).
static void PollStats(u64 ticks)
{
    static u32          polls;
    static u64          total, longest;
    static GameMemStats sum;
    GameMemStats        poll;

    GameMem_TakeStats(&poll);
    polls++;
    sum.reads += poll.reads;
    sum.failedReads += poll.failedReads;
    sum.maps += poll.maps;
    sum.mapFailures += poll.mapFailures;
    sum.unmapFailures += poll.unmapFailures;
    sum.skippedPolls += poll.skippedPolls;
    if (poll.mapFailures + poll.unmapFailures > 0)
    {
        sum.lastError = poll.lastError;
        sum.lastErrorAddress = poll.lastErrorAddress;
    }
    total += ticks;
    if (ticks > longest)
        longest = ticks;
    if (polls < STATS_POLLS)
        return;

    g_statsWindows++;
    bool trouble = sum.skippedPolls > 0 || sum.unmapFailures > 0;
    if (!trouble && g_statsWindows != 1 && g_statsWindows % STATS_EVERY != 0)
    {
        polls = 0;
        total = longest = 0;
        memset(&sum, 0, sizeof(sum));
        return;
    }

    // The pages the last poll read: which pointers led where (e.g. an enemy's actor).
    u32  pages[16];
    char list[16 * 9 + 1] = "";
    int  count = GameMem_LastPages(pages, 16);
    for (int i = 0; i < count; i++)
        snprintf(list + i * 9, sizeof(list) - (size_t)i * 9, " %08lX", (unsigned long)pages[i]);
    Log("poll: %lu polls (%lu skipped), avg %llu us, max %llu us, per poll %lu reads (%lu.%02lu unreadable), "
        "%lu.%02lu map calls; failed maps %lu, unmaps %lu (last %08lX at %08lX); pages:%s",
        (unsigned long)polls, (unsigned long)sum.skippedPolls,
        total * 1000000 / SYSCLOCK_ARM11 / polls, longest * 1000000 / SYSCLOCK_ARM11,
        (unsigned long)(sum.reads / polls), (unsigned long)(sum.failedReads / polls), (unsigned long)(sum.failedReads * 100 / polls % 100),
        (unsigned long)(sum.maps / polls), (unsigned long)(sum.maps * 100 / polls % 100),
        (unsigned long)sum.mapFailures, (unsigned long)sum.unmapFailures,
        (unsigned long)sum.lastError, (unsigned long)sum.lastErrorAddress, list);
    polls = 0;
    total = longest = 0;
    memset(&sum, 0, sizeof(sum));
}

bool Platform_ReadMemory(uint32_t address, uint8_t size, uint32_t *value)
{
    return GameMem_Read(address, size, value);
}

// Holds the notification light (the one by the hinge) on the unlock colour, or turns it off.
static void SetNotificationLight(bool on)
{
    InfoLedPattern pattern;
    Handle         session = 0;

    memset(&pattern, 0, sizeof(pattern));
    pattern.delay = 0x10;
    pattern.smoothing = 0x10;
    if (on)
    {
        memset(pattern.redPattern, LIGHT_RED, sizeof(pattern.redPattern));
        memset(pattern.greenPattern, LIGHT_GREEN, sizeof(pattern.greenPattern));
        memset(pattern.bluePattern, LIGHT_BLUE, sizeof(pattern.bluePattern));
    }

    // Not blocking: the service can be full, and then Rosalina's way in is to share a
    // session someone else already has.
    srvSetBlockingPolicy(true);
    Result res = srvGetServiceHandle(&session, "mcu::HWC");
    srvSetBlockingPolicy(false);
    if (R_FAILED(res))
        res = svcControlService(0, &session, "mcu::HWC");       // SERVICEOP_STEAL_CLIENT_SESSION
    if (R_SUCCEEDED(res))
    {
        Handle *handle = mcuHwcGetSessionHandle();
        *handle = session;
        res = MCUHWC_SetInfoLedPattern(&pattern);
        *handle = 0;
        svcCloseHandle(session);
    }
    if (R_FAILED(res))
        Log("light: %08lX", res);
}

// What one poll unlocked (Platform_Unlocked; already saved), for ShowUnlocks after it.
static struct
{
    int  count;
    char names[BANNERS_EACH][64];   // the first ones, each with the count it brought
    char progress[BANNERS_EACH][16];
    char list[160];                 // every name, comma-separated (Overlay_Show cuts it to fit)
    int  parts;                     // parts of achievements done (Platform_PartDone)
    char partNames[BANNERS_EACH][96];   // "<achievement>: <part>"
    char partProgress[BANNERS_EACH][12];
} g_unlocks;

void Platform_PartDone(const char *name, const char *part, int done, int total)
{
    Log("part done: %s: %s (%d/%d)", name, part, done, total);
    int n = g_unlocks.parts++;
    if (n < BANNERS_EACH)
    {
        snprintf(g_unlocks.partNames[n], sizeof(g_unlocks.partNames[n]), "%s: %s", name, part);
        snprintf(g_unlocks.partProgress[n], sizeof(g_unlocks.partProgress[n]), "%d/%d", done, total);
    }
}

void Platform_Unlocked(const char *name, const char *description)
{
    (void)description;
    int  unlocked, total;
    char progress[16];

    Achievements_Progress(&unlocked, &total);
    snprintf(progress, sizeof(progress), "%d/%d", unlocked, total);
    Log("unlocked: %s (%s)", name, progress);

    int n = g_unlocks.count++;
    if (n < BANNERS_EACH)
    {
        snprintf(g_unlocks.names[n], sizeof(g_unlocks.names[n]), "%s", name);
        memcpy(g_unlocks.progress[n], progress, sizeof(progress));
    }
    size_t used = strlen(g_unlocks.list);
    snprintf(g_unlocks.list + used, sizeof(g_unlocks.list) - used, "%s%s", used > 0 ? ", " : "", name);
}

// The Screenshots setting: an unlock banner's screenshot, taken as the banner goes up (Overlay_AtMoment)
// with the game going on, and written in the background (screenshot.h).
static void TakeScreenshot(void *unused)
{
    (void)unused;
    Screenshot_Take(g_game, Overlay_Tick);
}

// Logs the last screenshot once its files are written (with wait: waits for them), and gives back
// the memory it held.
static void ReportScreenshot(bool wait)
{
    char text[400];
    if (!Screenshot_Report(text, sizeof(text), wait))
        return;
    Log("screenshot: %s", text);
    Heap_Trim();
}

// Shows what the last poll unlocked: a banner each, or, when more than BANNERS_EACH
// unlocked at once (a save loading with many already done), one banner for all of
// them ("13 achievements unlocked!" over their names) instead of a long run. Then a
// banner for each part of an achievement done (up to BANNERS_EACH; the rest are logged).
static void ShowUnlocks(void)
{
    int count = g_unlocks.count;
    if (count == 0 && g_unlocks.parts == 0)
        return;

    // A sound with each banner (sfx.h): the game's last achievement gets the app's "game complete".
    int unlocked, total;
    Achievements_Progress(&unlocked, &total);
    bool    complete = count > 0 && total > 0 && unlocked == total;
    SfxId   sounds[3];
    int     wanted = 0;
    if (complete)
        sounds[wanted++] = SFX_COMPLETE;
    if (count > 0)
        sounds[wanted++] = SFX_SAVED;
    if (g_unlocks.parts > 0)
        sounds[wanted++] = SFX_NOTICE;
    // A screenshot needs memory for its copies of the screens (screenshot.c): the copies of the game's
    // memory (164 KB) aren't needed until the next poll, which takes them again (as the menu does), once
    // there's room (while the screenshot is written, polls may be skipped). None while the game isn't
    // in front (the HOME Menu would be in it).
    u32  applet;
    bool shots = count > 0 && Screenshot_Wanted() && Menu_GameInFront(&applet);
    if (shots)
    {
        GameMem_FreeCopies();
        Heap_Trim();
    }
    BannerLookOn();
    Sfx_Load(sounds, wanted, "unlock");

    if (count > 0)
        SetNotificationLight(true);
    if (count > 0 && count <= BANNERS_EACH)
    {
        for (int i = 0; i < count; i++)
        {
            if (!(complete && i == count - 1 && Sfx_Play(SFX_COMPLETE)))
                Sfx_Play(SFX_SAVED);
            if (shots)
            {
                ReportScreenshot(true);         // (the last banner's, if it's still being written)
                Overlay_AtMoment(SHOT_AT_MS, TakeScreenshot, NULL);
            }
            Overlay_Show("Achievement unlocked!", g_unlocks.names[i], g_unlocks.progress[i], BANNER_MS);
            LogBannerStats();
        }
    }
    else if (count > BANNERS_EACH)
    {
        char title[40], progress[16];
        if (!(complete && Sfx_Play(SFX_COMPLETE)))
            Sfx_Play(SFX_SAVED);
        snprintf(title, sizeof(title), "%d achievements unlocked!", count);
        snprintf(progress, sizeof(progress), "%d/%d", unlocked, total);
        Log("banner: %d unlocked at once, one banner", count);
        if (shots)
        {
            ReportScreenshot(true);
            Overlay_AtMoment(SHOT_AT_MS, TakeScreenshot, NULL);
        }
        Overlay_Show(title, g_unlocks.list, progress, BANNER_MS);
        LogBannerStats();
    }
    if (count > 0)
        SetNotificationLight(false);
    for (int i = 0; i < g_unlocks.parts && i < BANNERS_EACH; i++)
    {
        Sfx_Play(SFX_NOTICE);
        Overlay_Show("Achievement progress", g_unlocks.partNames[i], g_unlocks.partProgress[i], BANNER_MS);
        LogBannerStats();
    }
    Sfx_Release();
    BannerLookOff();
    memset(&g_unlocks, 0, sizeof(g_unlocks));
}

// Reads the game's SMDH ("icon" in its ExeFS) through the SaveDataAndContent
// archive, trying the media type FS launched it from, then SD, game card and
// NAND. Logs each step's result.
static bool ReadSmdh(u32 pid, u64 titleId, u8 *smdh)
{
    static const u32    iconPath[5] = { 0, 0, 2, 0x6E6F6369, 0 };   // ExeFS file "icon"
    FS_ProgramInfo      info = { 0 };
    u32                 media[4] = { MEDIATYPE_SD, MEDIATYPE_SD, MEDIATYPE_GAME_CARD, MEDIATYPE_NAND };

    Result res = FSUSER_GetProgramLaunchInfo(&info, pid);
    Log("title: launch info %08lX (program %016llX, media %d)", res, (unsigned long long)info.programId,
        (int)info.mediaType);
    if (R_SUCCEEDED(res))
    {
        media[0] = info.mediaType;
        titleId = info.programId;
    }

    for (u32 i = 0; i < 4; i++)
    {
        if (i > 0 && media[i] == media[0])
            continue;

        u32     archivePath[4] = { (u32)titleId, (u32)(titleId >> 32), media[i], 0 };
        FS_Path archive = { PATH_BINARY, sizeof(archivePath), archivePath };
        FS_Path path = { PATH_BINARY, sizeof(iconPath), iconPath };
        Handle  file;
        u64     size = 0;
        u32     read = 0;

        res = FSUSER_OpenFileDirectly(&file, ARCHIVE_SAVEDATA_AND_CONTENT, archive, path, FS_OPEN_READ, 0);
        if (R_SUCCEEDED(res))
        {
            // ExeFS files are read whole, in one call.
            res = FSFILE_GetSize(file, &size);
            if (R_SUCCEEDED(res))
                res = FSFILE_Read(file, &read, 0, smdh, size < SMDH_SIZE ? (u32)size : SMDH_SIZE);
            FSFILE_Close(file);
        }
        Log("title: media %lu: %08lX (size %llu, read %lu)", media[i], res, (unsigned long long)size, read);

        if (R_SUCCEEDED(res) && read >= 0x408 && memcmp(smdh, "SMDH", 4) == 0)
            return true;
    }
    return false;
}

// Saves a supported game's SMDH as title.smdh in its folder (Achievements_Folder: the game's,
// for another release too), once, for the viewer app: a game card's title and icon can't be
// read when it isn't inserted.
static void CacheSmdh(const u8 *smdh)
{
    char    path[64];
    Handle  file;
    u64     size = 0;
    u32     written = 0;

    if (Achievements_Folder()[0] == '\0')
        return;
    snprintf(path, sizeof(path), "%s/title.smdh", Achievements_Folder());
    if (R_FAILED(OpenSdFile(&file, path, FS_OPEN_READ | FS_OPEN_WRITE | FS_OPEN_CREATE)))
        return;
    Result res = FSFILE_GetSize(file, &size);
    if (R_SUCCEEDED(res) && size == 0)
    {
        res = FSFILE_Write(file, &written, 0, smdh, SMDH_SIZE, FS_WRITE_FLUSH);
        Log("title: saved %s: %08lX", path, res);
    }
    FSFILE_Close(file);
}

// The game's title: the definitions' "@title" if they have one, else its SMDH's (else the process
// name). Returns whether the SMDH could be read (it's cached for the app either way), so a launch
// that couldn't read it yet tries again.
static bool ReadSmdhTitle(u32 pid, u64 titleId, char *out, size_t capacity);

static bool ReadGameTitle(u32 pid, u64 titleId, char *out, size_t capacity)
{
    bool read = ReadSmdhTitle(pid, titleId, out, capacity);
    if (Achievements_Title()[0] != '\0')
        snprintf(out, capacity, "%s", Achievements_Title());
    return read;
}

// The game's short title from its SMDH, "This game" if it can't be shown; false, and the process name, if the
// SMDH couldn't be read.
static bool ReadSmdhTitle(u32 pid, u64 titleId, char *out, size_t capacity)
{
    u8 *smdh = malloc(SMDH_SIZE);   // only while reading (14 KB)

    out[0] = '\0';
    if (smdh != NULL && ReadSmdh(pid, titleId, smdh))
    {
        if (Achievements_Count() > 0)
            CacheSmdh(smdh);                            // another release: the game's folder
        if (!Chars_SmdhTitle(out, capacity, smdh))      // in characters the fonts don't have (Japanese)
            snprintf(out, capacity, "This game");
    }
    free(smdh);
    if (out[0] != '\0')
        return true;

    Handle process;
    if (R_SUCCEEDED(svcOpenProcess(&process, pid)))
    {
        s64 name[2] = { 0, 0 };
        svcGetProcessInfo(&name[0], process, PROCESS_NAME);
        svcCloseHandle(process);
        snprintf(out, capacity, "%.8s", (const char *)name);
    }
    return false;
}

// Luma's Rosalina menu's combination, as Rosalina read it at boot (L + Down + Select if none was set): the
// in-game list leaves those buttons to it.
static void LoadRosalina(void)
{
    s64 out = 0;
    if (R_FAILED(svcGetSystemInfo(&out, 0x10000, 0x101)))
        return;
    u32 combo = out == 0 ? HOTKEY_ROSALINA_DEFAULT : (u32)out;
    Menu_SetRosalina(combo);
    char names[48];
    if ((combo & ~HOTKEY_BUTTONS) == 0)
        Hotkey_Text(combo, " + ", names, sizeof(names));
    else
        snprintf(names, sizeof(names), "%08lX", combo);
    Log("menu: Rosalina's menu opens with %s", names);
}

// The menu's buttons: hotkey.txt (written by the app's settings), else R + A + Left. Logged when they change.
static void LoadHotkey(void)
{
    static u32 last;
    char       text[64];
    u32        length, keys = 0;

    if (Platform_ReadFile(HOTKEY_PATH, text, sizeof(text) - 1, &length))
        keys = Hotkey_Parse(text);
    if (keys == 0)
        keys = HOTKEY_DEFAULT;
    Menu_SetHotkey(keys);
    if (keys != last)
    {
        char names[48];
        Hotkey_Text(keys, " + ", names, sizeof(names));
        Log("menu: opens with %s", names);
        last = keys;
    }
}

// True if the user chose in the app to earn achievements in patched games.
static bool PatchedGamesAllowed(void)
{
    Handle file;

    if (R_FAILED(OpenSdFile(&file, ALLOW_PATCHED_PATH, FS_OPEN_READ)))
        return false;
    FSFILE_Close(file);
    return true;
}

// The name of a Luma patch or mod for this game in /luma/titles/<TitleID>/, or
// NULL. A patched game may not behave as its achievement conditions expect.
// (exheader.bin and locale.txt are left out: they don't change the game's logic.)
// With Luma's "Enable game patching" off the files aren't applied, so they don't count.
static const char *FindGamePatch(u64 titleId)
{
    static const char *const names[] = { "code.bin", "code.bps", "code.ips", "code.ups" };
    char path[64];
    s64  config;

    if (R_SUCCEEDED(svcGetSystemInfo(&config, 0x10000, 3)) && !(config & BIT(LUMA_PATCHGAMES_BIT)))
        return NULL;

    for (u32 i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        Handle file;

        snprintf(path, sizeof(path), "/luma/titles/%016llX/%s", (unsigned long long)titleId, names[i]);
        if (R_SUCCEEDED(OpenSdFile(&file, path, FS_OPEN_READ)))
        {
            FSFILE_Close(file);
            return names[i];
        }
    }

    FS_Archive  sd;
    Handle      dir;

    if (R_FAILED(FSUSER_OpenArchive(&sd, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""))))
        return NULL;
    snprintf(path, sizeof(path), "/luma/titles/%016llX/romfs", (unsigned long long)titleId);
    bool found = R_SUCCEEDED(FSUSER_OpenDirectory(&dir, sd, fsMakePath(PATH_ASCII, path)));
    if (found)
        FSDIR_Close(dir);
    FSUSER_CloseArchive(sd);
    return found ? "romfs" : NULL;
}

// Luma's plugin loader puts a plugin's header here in the game's memory (rosalina's plgldr.h
// PluginHeader), before the game's first instruction runs (its loader loads the plugin right
// after creating the process).
#define PLUGIN_HEADER_VA    0x07000000
#define PLUGIN_MAGIC        0x24584733      // "3GX$"

// The path of the plugin Luma loaded last, from its plugin loader ("plg:ldr" command 10, as
// rosalina's PLGLDR__GetPluginPath sends it). The port takes one session, which a running
// plugin may hold; then this shares that session, Rosalina's way.
static Result GetPluginPath(char *path, size_t size)
{
    static char reply[256];
    Handle      port = 0;

    Result res = svcConnectToPort(&port, "plg:ldr");
    if (R_FAILED(res))
        res = svcControlService(0, &port, "plg:ldr");       // SERVICEOP_STEAL_CLIENT_SESSION
    if (R_FAILED(res))
        return res;

    memset(reply, 0, sizeof(reply));
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(10, 0, 2);
    cmdbuf[1] = IPC_Desc_Buffer(255, IPC_BUFFER_RW);
    cmdbuf[2] = (u32)reply;
    res = svcSendSyncRequest(port);
    if (R_SUCCEEDED(res))
        res = cmdbuf[1];
    svcCloseHandle(port);
    if (R_SUCCEEDED(res))
        snprintf(path, size, "%s", reply);
    return res;
}

// Whether a Luma plugin runs in the game and the definitions block it ("@block-plugin"), on
// the game's first poll (GameMem_BeginPoll done). If so, *name gets the plugin's file name
// for the start banner.
static bool PluginBlocked(char *name, size_t size)
{
    u32 magic = 0;

    if (Achievements_PluginBlockCount() == 0)
        return false;
    if (!Platform_ReadMemory(PLUGIN_HEADER_VA, 4, &magic) || magic != PLUGIN_MAGIC)
        return false;                       // no plugin in this game

    char   path[256] = "";
    Result res = GetPluginPath(path, sizeof(path));
    bool   known = R_SUCCEEDED(res) && path[0] != '\0';
    bool   blocked = Achievements_PluginBlocked(known ? path : NULL);
    const char *file = strrchr(path, '/');
    snprintf(name, size, "%.*s", (int)size - 1, known ? (file != NULL ? file + 1 : path) : "a plugin");
    if (known)
        Log("plugin: %s: %s", path, blocked ? "blocked by the game's definitions, not tracking" : "allowed");
    else
        Log("plugin: running, path unknown (%08lX): %s", res, blocked ? "blocked (any plugin), not tracking" : "allowed");
    return blocked;
}

// The game isn't a version its definitions are for ("@version" lines), on its first poll
// (GameMem_BeginPoll done). If so, name gets the version they need ("" if unnamed).
static bool WrongVersion(char *name, size_t size)
{
    uint32_t seen;

    if (Achievements_VersionCount() == 0)
        return false;
    bool match = Achievements_VersionMatches(&seen);
    snprintf(name, size, "%s", Achievements_VersionName());
    Log("version: %s%s (read %08lX), %s", match ? "" : "not ", name[0] != '\0' ? name : "the definitions' version",
        seen, match ? "tracking" : "not tracking");
    return !match;
}

// "<game>, <unlocked>/<total> achievements unlocked" (or why achievements are
// off), the game's name cut with "..." to fit.
static void ShowStartBanner(bool supported, bool patched, bool noMemory, const char *plugin, const char *version)
{
    char    suffix[64], title[96], message[160];
    int     unlocked, total;

    if (version != NULL && version[0] != '\0')
        snprintf(suffix, sizeof(suffix), ", achievements need version %.15s", version);
    else if (version != NULL)
        snprintf(suffix, sizeof(suffix), ", achievements off: wrong version");
    else if (plugin != NULL)
        snprintf(suffix, sizeof(suffix), ", achievements off: %.28s", plugin);
    else if (patched)
        snprintf(suffix, sizeof(suffix), ", patched, achievements off");
    else if (noMemory)
        snprintf(suffix, sizeof(suffix), ", achievements off: low memory");
    else if (supported)
    {
        Achievements_Progress(&unlocked, &total);
        snprintf(suffix, sizeof(suffix), ", %d/%d achievements unlocked", unlocked, total);
    }
    else
        snprintf(suffix, sizeof(suffix), ", achievements not supported");

    BannerLookOn();             // (its font measures the name)
    Overlay_Ellipsize(title, sizeof(title), g_gameTitle, Overlay_BannerWidth() - Overlay_TextWidth(suffix));
    snprintf(message, sizeof(message), "%s%s", title, suffix);

    Log("start banner: %s", message);
    // The app's popup sound, or its problem sound when the achievements are off.
    SfxId sound = version != NULL || plugin != NULL || patched || noMemory ? SFX_ERROR : SFX_NOTICE;
    Sfx_Load(&sound, 1, "start banner");
    Sfx_Play(sound);
    Overlay_Show("3DS Achievements", message, "", START_BANNER_MS);
    Sfx_Release();
    BannerLookOff();
    LogBannerStats();
}

// True while this title is really the Homebrew Launcher: Luma runs a 3DSX in
// place of the title in its shared config (hbldr_3dsx_tid, which Rosalina can
// switch to another title). Same check as Luma's loader, ignoring the platform bits.
static bool IsHomebrewHost(u64 titleId)
{
    u64 host = *(volatile u64 *)(OS_SHAREDCFG_VADDR + 0x800);
    return host != 0 && ((titleId ^ host) & ~0xF0000000ULL) == 0;
}

// Whether process pid is an application (title ID 00040000xxxxxxxx), and its title ID.
static bool IsApplication(u32 pid, u64 *titleId)
{
    Handle  process;
    s64     tid;

    if (R_FAILED(svcOpenProcess(&process, pid)))
        return false;
    Result res = svcGetProcessInfo(&tid, process, PROCESS_TITLE_ID);
    svcCloseHandle(process);
    *titleId = (u64)tid;
    return R_SUCCEEDED(res) && ((u64)tid >> 32) == 0x00040000;
}

// The running application, if any. Checks the one found last time first (process
// IDs aren't reused, so while it's alive it's still the game) and only lists every
// process (~100 kernel calls each poll) when it's gone.
static bool FindApplication(u32 *pid, u64 *titleId)
{
    static u32 last;
    u32 pids[64];
    s32 count;

    if (last != 0 && IsApplication(last, titleId))
    {
        *pid = last;
        return true;
    }
    last = 0;
    if (R_FAILED(svcGetProcessList(&count, pids, 64)))
        return false;
    for (s32 i = 0; i < count; i++)
        if (IsApplication(pids[i], titleId))
        {
            *pid = last = pids[i];
            return true;
        }
    return false;
}

//------------------------------------------------------------------------------
// Start with the console (the app's setting, autostart_files.h)
//------------------------------------------------------------------------------

#define ERRDISP_TITLE_ID    0x0004003000008A02ULL

static bool g_bootPending;      // started with the console: AUTOSTART_TRY stays until the HOME Menu is up
static bool g_exitWhenUp;       // and the user turned the tracker off: it leaves then

static bool SdExists(const char *path)
{
    Handle file;

    if (R_FAILED(OpenSdFile(&file, path, FS_OPEN_READ)))
        return false;
    FSFILE_Close(file);
    return true;
}

// Deletes a file, or a folder if it's empty.
static void SdDelete(const char *path, bool folder)
{
    FS_Archive sd;

    if (R_FAILED(FSUSER_OpenArchive(&sd, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""))))
        return;
    if (folder)
        FSUSER_DeleteDirectory(sd, fsMakePath(PATH_ASCII, path));
    else
        FSUSER_DeleteFile(sd, fsMakePath(PATH_ASCII, path));
    FSUSER_CloseArchive(sd);
}

// A game whose files are still where cards kept them before 2026-11-21 (/achievements/<TitleID>):
// moves its folder into /achievements/games, and for another release the release's own folder
// (its version.txt) too. Called right after Achievements_Load, before anything is written there.
// A folder the games folder already has is left for the app to merge (Games_MoveOldFolders).
// Returns whether anything moved (the achievements then need loading again, from there).
static bool MoveToGamesFolder(u64 titleId)
{
    FS_Archive  sd;
    u64         ids[2] = { Achievements_GameId(), titleId };
    bool        moved = false;

    if (R_FAILED(FSUSER_OpenArchive(&sd, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""))))
        return false;
    for (int i = 0; i < (ids[1] == ids[0] ? 1 : 2); i++)
    {
        char    from[48], to[48];
        Handle  dir;
        snprintf(from, sizeof(from), ACHIEVEMENTS_OLD "/%016llX", (unsigned long long)ids[i]);
        snprintf(to, sizeof(to), ACHIEVEMENTS_GAMES "/%016llX", (unsigned long long)ids[i]);
        if (R_FAILED(FSUSER_OpenDirectory(&dir, sd, fsMakePath(PATH_ASCII, from))))
            continue;                       // not in the old place
        FSDIR_Close(dir);
        if (R_SUCCEEDED(FSUSER_OpenDirectory(&dir, sd, fsMakePath(PATH_ASCII, to))))
        {
            FSDIR_Close(dir);
            Log("games folder: %s is there too, the app merges them", to);
            continue;
        }
        FSUSER_CreateDirectory(sd, fsMakePath(PATH_ASCII, ACHIEVEMENTS_GAMES), 0);   // (fails if it's there)
        Result res = FSUSER_RenameDirectory(sd, fsMakePath(PATH_ASCII, from), sd, fsMakePath(PATH_ASCII, to));
        Log("games folder: moved %s to %s: %08lX", from, to, res);
        moved = moved || R_SUCCEEDED(res);
    }
    FSUSER_CloseArchive(sd);
    return moved;
}

// The system is up: an application, a system application (System Settings...) or an applet
// (the HOME Menu) is running. ErrDisp, an applet too, doesn't count.
static bool SystemUp(void)
{
    u32 pids[64];
    s32 count;

    if (R_FAILED(svcGetProcessList(&count, pids, 64)))
        return true;        // can't tell: nothing to guard
    for (s32 i = 0; i < count; i++)
    {
        Handle  process;
        s64     tid;

        if (R_FAILED(svcOpenProcess(&process, pids[i])))
            continue;
        Result res = svcGetProcessInfo(&tid, process, PROCESS_TITLE_ID);
        svcCloseHandle(process);
        u32 high = (u32)((u64)tid >> 32);
        if (R_SUCCEEDED(res) && (high == 0x00040000 || high == 0x00040010 || high == 0x00040030)
            && ((u64)tid & ~0xF0000000ULL) != ERRDISP_TITLE_ID)
            return true;
    }
    return false;
}

// Turns the setting off: removes the app's copy of the module's exheader (only if the tracker
// is first in its list) and the record, and tells the app why.
static void AutostartOff(void)
{
    char                text[256], path[64];
    u32                 length;
    unsigned long long  host = 0;

    if (Platform_ReadFile(AUTOSTART_RECORD, text, sizeof(text) - 1, &length))
    {
        const char *at = strstr(text, "host ");
        if (at != NULL)
            host = strtoull(at + 5, NULL, 16);
    }
    if (host != 0)
    {
        Handle  file;
        u64     first = 0;
        u32     read = 0;

        snprintf(path, sizeof(path), AUTOSTART_TITLES "/%016llX/exheader.bin", host);
        if (R_SUCCEEDED(OpenSdFile(&file, path, FS_OPEN_READ)))
        {
            FSFILE_Read(file, &read, AUTOSTART_DEPS_OFFSET, &first, sizeof(first));
            FSFILE_Close(file);
            if (read == sizeof(first) && first == TRACKER_TID)
            {
                SdDelete(path, false);
                snprintf(path, sizeof(path), AUTOSTART_TITLES "/%016llX", host);
                SdDelete(path, true);
                Log("autostart: removed " AUTOSTART_TITLES "/%016llX/exheader.bin", host);
            }
        }
    }
    SdDelete(AUTOSTART_RECORD, false);
    Platform_AppendFile(AUTOSTART_FAILED, "a start of the 3DS that started the tracker didn't reach the HOME Menu\n");
}

// When the console started the tracker (nothing is running yet), it guards the boot: if the
// last start that started it never got to the HOME Menu, maybe because of it, the setting is
// turned off and the tracker leaves at once (false). Otherwise this start is marked until the
// HOME Menu is up.
static bool BootGuard(void)
{
    if (SystemUp())
        return true;        // started by the app
    Log("autostart: started with the console");
    if (SdExists(AUTOSTART_TRY))
    {
        Log("autostart: the last start of the 3DS that started the tracker didn't reach the HOME Menu: turned off");
        AutostartOff();
        SdDelete(AUTOSTART_TRY, false);
        return false;
    }
    g_bootPending = Platform_AppendFile(AUTOSTART_TRY, "1\n");
    g_exitWhenUp = SdExists(AUTOSTART_OFF);
    if (g_exitWhenUp)
        Log("autostart: the tracker is turned off in the app: it leaves once the HOME Menu is up");
    return !(g_exitWhenUp && !g_bootPending);
}

// A game with achievements started: when, in its folder (played.h), for the app's most recently
// played games. Nothing if the clock isn't set.
static void NotePlayed(void)
{
    char path[96], text[24];
    u64  now = osGetTime() / 1000;
    if (Achievements_Folder()[0] == '\0' || now < PLAYED_FROM_1900)
        return;
    now -= PLAYED_FROM_1900;
    if (now < PLAYED_EARLIEST || now >= PLAYED_LATEST)
        return;
    snprintf(path, sizeof(path), "%s/" PLAYED_FILE, Achievements_Folder());
    int n = snprintf(text, sizeof(text), "%llu\n", (unsigned long long)now);
    if (!Platform_WriteFile(path, text, (uint32_t)n))
        Log("played: couldn't write %s", path);
}

// The game closed (or another one started): everything it took goes back to the system.
static void UnloadGame(void)
{
    bool tracked = Achievements_Count() > 0;

    Achievements_SaveMeasured();        // the latest measured progress, for the app
    Achievements_Unload();
    GameMem_Release();
    Heap_Trim();
    if (tracked)
        Log("memory: game closed, heap back to %lu KB, %lu KB free", Heap_Size() / 1024, Heap_SystemFree() / 1024);
}

int main(void)
{
    Handle  notification = 0;
    u64     loadedTitle = 0;
    bool    active = false;
    bool    patched = false;        // has definitions, but isn't tracked (see FindGamePatch)
    bool    checked = false;        // this game's version and plugin looked at (on its first poll)
    char    blockedPlugin[32] = ""; // a plugin its definitions block runs in it: not tracked
    bool    wrongVersion = false;   // it isn't a version its definitions are for: not loaded
    char    neededVersion[24] = ""; // the version they're for ("@version" name)
    bool    dropAchievements = false;   // unload them once this poll is over (wrongVersion)
    char    blockedWhy[96];         // what the menu says instead of the list
    bool    noMemory = false;       // couldn't be loaded: too little memory left (see heap.c)
    bool    haveTitle = false;      // from the SMDH, not the process name
    bool    startShown = false;     // this game's start banner
    u64     startAt = 0;

    g_status.stage = STAGE_MAIN;
    Heap_Init();
    Sfx_SetLog(Log);
    Log("tracker started");
    Log("memory: %lu KB free at start (limit %lu KB, Base region %lu KB now); stack %lu KB (%08lX); "
        "no heap until a game with achievements runs", g_status.freeMemory / 1024, Heap_LimitFree() / 1024,
        Heap_RegionFree() / 1024, g_status.heapSize / 1024, g_status.heapResult);
    g_status.stage = STAGE_LOGGED;
    LoadRosalina();
    if (!BootGuard())
    {
        Log("tracker stopping");
        return 0;
    }
    Result res = srvEnableNotification(&notification);
    if (R_SUCCEEDED(res))
        res = srvSubscribe(NOTIF_TERMINATE);
    bool canStop = R_SUCCEEDED(res);
    Log("shutdown notification: %08lX", res);

    while (true)
    {
        // Sleep one poll, waking early for a shutdown request.
        if (!canStop)
            svcSleepThread(POLL_NS);
        else if (svcWaitSynchronization(notification, POLL_NS) == 0)
        {
            u32 id = 0;
            srvReceiveNotification(&id);
            if (id == NOTIF_TERMINATE)
                break;
        }
        g_status.polls++;
        if (g_status.stage < STAGE_POLLING)
            g_status.stage = STAGE_POLLING;
        Sfx_Poll();                 // frees the last banner's or the menu's sounds once they're over
        ReportScreenshot(false);    // once its files are written

        if (g_bootPending && SystemUp())
        {
            SdDelete(AUTOSTART_TRY, false);
            g_bootPending = false;
            Log("autostart: the HOME Menu is up");
            if (g_exitWhenUp)
                break;
        }

        u32 pid;
        u64 titleId;
        if (!FindApplication(&pid, &titleId) || IsHomebrewHost(titleId) || titleId == APP_TITLE_ID)     // not games
        {
            if (loadedTitle != 0)
                UnloadGame();
            loadedTitle = 0;
            active = false;
            continue;
        }

        g_status.stage = STAGE_GAME;
        g_status.gameTitleLow = (u32)titleId;

        if (titleId != loadedTitle)
        {
            if (loadedTitle != 0)
                UnloadGame();
            loadedTitle = titleId;
            Heap_TakeRefused();
            active = Achievements_Load(titleId);
            if (active && MoveToGamesFolder(titleId))
                active = Achievements_Load(titleId);    // its files are in the games folder now
            u32 refused = Heap_TakeRefused();
            noMemory = !active && refused > 0;    // it may have achievements: they couldn't be loaded
            haveTitle = ReadGameTitle(pid, titleId, g_gameTitle, sizeof(g_gameTitle));
            Log("game %016llX (%s): %d achievement line(s)", (unsigned long long)titleId, g_gameTitle,
                Achievements_Count());
            if (Achievements_GameId() != titleId)
                Log("game: another release of %016llX (version.txt)", (unsigned long long)Achievements_GameId());
            NotePlayed();
            const char *patch = active ? FindGamePatch(titleId) : NULL;
            patched = patch != NULL && !PatchedGamesAllowed();
            LoadHotkey();           // the app may have changed it since the last game
            if (patched)
                active = false;     // the menu can still list its achievements
            if (patch != NULL)
                Log("game is patched (%s): %s", patch, patched ? "not tracking" : "tracking, allowed in the app");

            // What it took: its achievements, then the copies of its memory (GameMem_BeginPoll
            // takes them again if they couldn't be had yet). Trimmed first: the file buffers
            // and the title's icon data are freed by now, and malloc doesn't count free room
            // at the heap's end when it grows it, so they'd make it ask for more than needed.
            Heap_Trim();
            bool copies = !active || GameMem_Acquire();
            refused += Heap_TakeRefused();
            if (Achievements_Count() > 0 || refused > 0)
                Log("memory: heap %lu KB, %lu KB free%s", Heap_Size() / 1024, Heap_SystemFree() / 1024,
                    noMemory ? "; not enough left to load this game's achievements"
                    : !copies ? "; not enough left to read the game yet" : "");
            checked = false;
            blockedPlugin[0] = '\0';
            wrongVersion = false;
            neededVersion[0] = '\0';
            startShown = false;
            startAt = osGetTime() + START_DELAY_MS;
            g_statsWindows = 0;     // this game's first stats window gets logged
        }

        // Once per launch, a few seconds in (the game is drawing by then and
        // FS can read its title), unless it's suspended behind HOME. A tracked game's
        // version and plugin are known first (its first poll).
        u32 applet;
        if (!startShown && osGetTime() >= startAt && (checked || !active) && Menu_GameInFront(&applet))
        {
            if (!haveTitle)
            {
                haveTitle = ReadGameTitle(pid, titleId, g_gameTitle, sizeof(g_gameTitle));
                Heap_Trim();
            }
            ShowStartBanner(active, patched, noMemory, blockedPlugin[0] != '\0' ? blockedPlugin : NULL,
                            wrongVersion ? neededVersion : NULL);
            startShown = true;
        }

        bool menu = Menu_HotkeyHeld();
        if ((!active && !menu) || R_FAILED(svcOpenProcess(&g_game, pid)))
            continue;

        if (menu)
        {
            if (!haveTitle)     // FS may not have been ready right at launch
                haveTitle = ReadGameTitle(pid, titleId, g_gameTitle, sizeof(g_gameTitle));
            const char *advice = NULL;
            if (wrongVersion)
            {
                if (neededVersion[0] != '\0')
                    snprintf(blockedWhy, sizeof(blockedWhy), "This game's achievements need version %s.", neededVersion);
                else
                    snprintf(blockedWhy, sizeof(blockedWhy), "This game's achievements are for another version.");
                advice = "Update the game to earn them.";
            }
            else if (blockedPlugin[0] != '\0')
            {
                snprintf(blockedWhy, sizeof(blockedWhy), "This game's achievements can't be earned while %s is running.",
                         blockedPlugin);
                advice = "Start the game without it to earn them.";
            }
            if (!Menu_GameInFront(&applet))
                Log("menu: game not in front (active applet %lX)", applet);
            else
            {
                // The list pauses the game, so no poll needs the copies of its memory meanwhile
                // (164 KB): given back for the list's pictures and sounds, which didn't always fit
                // (2026-11-30, NSMB2 on an Old 3DS: 200 KB free with the list open, so no room for
                // 100 KB of sounds over heap.h's 192 KB reserve). The next poll takes them again.
                GameMem_FreeCopies();
                Heap_Trim();
                if (!Menu_Open(g_game, Achievements_GameId(),       // the game's folder (trophy.bin)
                               advice != NULL ? blockedWhy : NULL, advice))
                    Log("menu: couldn't pause the game (active applet %lX)", applet);
                else
                {
                    char stats[256];
                    Menu_Stats(stats, sizeof(stats));
                    Log("menu: touch %08lX, %s", Menu_TouchResult(), stats);
                }
            }
            Heap_Trim();            // the title's icon data, the menu's trophy icons
        }
        else
        {
            u64 start = svcGetSystemTick();
            if (GameMem_BeginPoll(g_game, pid))     // false: memory unreadable, don't check with zeros
            {
                // Before any condition is checked: a version the definitions aren't for turns
                // them off (and they're unloaded after this poll), as does a plugin they block.
                if (!checked && active)
                {
                    checked = true;
                    if (WrongVersion(neededVersion, sizeof(neededVersion)))
                    {
                        wrongVersion = true;
                        dropAchievements = true;
                        active = false;     // the menu says why instead of listing them
                    }
                    else if (PluginBlocked(blockedPlugin, sizeof(blockedPlugin)))
                        active = false;
                    else
                        blockedPlugin[0] = '\0';
                }
                if (active)
                {
                    Achievements_Update();
                    // Measured progress goes to measured.txt now and then (only when it changed),
                    // and when the game closes (UnloadGame).
                    static int measuredPolls;
                    if (++measuredPolls >= MEASURED_SAVE_POLLS)
                    {
                        measuredPolls = 0;
                        Achievements_SaveMeasured();
                    }
                }
            }
            GameMem_EndPoll();
            if (dropAchievements)
            {
                dropAchievements = false;
                Achievements_Unload();
                GameMem_Release();
                Heap_Trim();
                Log("memory: achievements not loaded, heap back to %lu KB, %lu KB free", Heap_Size() / 1024,
                    Heap_SystemFree() / 1024);
            }
            PollStats(svcGetSystemTick() - start);
            ShowUnlocks();          // after the poll, so several at once can share a banner
        }
        svcCloseHandle(g_game);
    }

    Log("tracker stopping");
    ReportScreenshot(true);         // (its files finished first)
    Sfx_Stop();
    Achievements_SaveMeasured();
    svcCloseHandle(notification);
    return 0;
}
