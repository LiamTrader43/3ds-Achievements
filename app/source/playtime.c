// Play time from the 3DS's play log (playtime.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "playtime.h"

#define FORMAT          1                   // playtime.txt's "version": another one is counted again
#define PLAYTIME_TEMP   PLAYTIME_FILE ".tmp"
#define TITLES_MOST     1024
#define LOG_MOST        0x11D28             // events PTM keeps (libctru's PTM_MAX_PLAY_EVENTS)
#define TAIL            2048                // events read from the log's end to find where the last count stopped
#define MARK            4                   // the last events counted, kept to find that place again
#define SEGMENT_MOST    (24 * 60)           // longer in front without a break: events are missing, not counted
#define APPLICATION     0x00040000u         // title ID high half of games (the titles kept)
#define INVALID_TITLE   0xFFFFFFFFFFFFFFFFull   // the events about the whole system, and DS mode

// The event types (libctru's PtmPlayEventType).
enum
{
    EVENT_LAUNCH,               // an application started (with the invalid title: DS mode began)
    EVENT_EXIT,                 // ... ended
    EVENT_APPLET_LAUNCH,        // the HOME Menu or another applet
    EVENT_APPLET_EXIT,
    EVENT_JUMP_TO_APPLICATION,  // back to a suspended application
    EVENT_LEAVE_APPLICATION,    // suspended (to the HOME Menu)
    EVENT_JUMP_TO_APPLET,
    EVENT_LEAVE_APPLET,
    EVENT_SHELL_CLOSE,          // the lid closed (sleep)
    EVENT_SHELL_OPEN,
    EVENT_SHUTDOWN,             // the system stopped (also written at the next start after a crash)
    EVENT_TIME_OLD,             // the clock changed: the time it had
    EVENT_TIME_NEW,             // ... and the time it got
};

_Static_assert(sizeof(PlayEvent) == 12, "PTM's events are 12 bytes");

typedef struct
{
    u64 titleId;
    u32 minutes, launches;
    u32 first, last;            // minutes since 2000: first launch, last time it was in front
} Title;

static Title    *s_titles;
static int       s_count, s_capacity;
static bool      s_known;
static PlayEvent s_mark[MARK];              // the last events counted, oldest first
static int       s_markCount;
static u32       s_through;                 // the minute of the last of them

// ---- Counting --------------------------------------------------------------------------------

typedef struct
{
    u64 front;                  // the application in front (0: none)
    u32 since;                  // ... since this minute
    u64 asleep;                 // the one in front when the lid closed
    u64 clock;                  // the one in front when the clock changed
    u32 latest;                 // the latest minute seen (a shutdown can be logged with an older one)
    int stretches, dropped;
    u32 minutes;
    bool changed;
} Counter;

static Title *Find(u64 titleId, bool create)
{
    for (int i = 0; i < s_count; i++)
        if (s_titles[i].titleId == titleId)
            return &s_titles[i];
    if (!create || (u32)(titleId >> 32) != APPLICATION)
        return NULL;
    if (s_count == s_capacity)
    {
        int capacity = s_capacity == 0 ? 64 : s_capacity * 2;
        if (capacity > TITLES_MOST)
            return NULL;
        Title *titles = realloc(s_titles, capacity * sizeof(Title));
        if (titles == NULL)
            return NULL;
        s_titles = titles;
        s_capacity = capacity;
    }
    Title *t = &s_titles[s_count++];
    memset(t, 0, sizeof(*t));
    t->titleId = titleId;
    return t;
}

// The application in front stops counting at minute `at`.
static void Stop(Counter *c, u32 at)
{
    if (c->front == 0)
        return;
    if (at < c->since || at - c->since > SEGMENT_MOST)
        c->dropped++;           // time went backwards, or an end is missing
    else
    {
        Title *t = Find(c->front, true);
        if (t != NULL)
        {
            t->minutes += at - c->since;
            if (at > t->last)
                t->last = at;
            c->minutes += at - c->since;
            c->changed = true;
        }
        c->stretches++;
    }
    c->front = 0;
}

static void Start(Counter *c, u64 titleId, u32 at)
{
    c->front = titleId;
    c->since = at;
}

static bool IsHomeMenu(u64 titleId)
{
    // Its title ID in each region: JPN, USA, EUR, CHN, KOR, TWN.
    static const u32 LOW[] = { 0x00008202, 0x00008F02, 0x00009802, 0x0000A102, 0x0000A902, 0x0000B102 };
    if ((u32)(titleId >> 32) != 0x00040030)
        return false;
    for (size_t i = 0; i < sizeof(LOW) / sizeof(LOW[0]); i++)
        if ((u32)titleId == LOW[i])
            return true;
    return false;
}

static void Count(Counter *c, const PlayEvent *e)
{
    u64 titleId = ((u64)e->tidHigh << 32) | e->tidLow;
    u32 at = PLAY_EVENT_MINUTE(*e);
    u32 latest = c->latest;
    if (at > c->latest)
        c->latest = at;

    switch (PLAY_EVENT_TYPE(*e))
    {
        case EVENT_LAUNCH:
        {
            Stop(c, at);
            c->asleep = c->clock = 0;
            if (titleId == INVALID_TITLE)       // DS mode: no 3DS application runs
                break;
            Start(c, titleId, at);
            Title *t = Find(titleId, true);
            if (t != NULL)
            {
                if (t->launches == 0 || at < t->first)
                    t->first = at;
                if (at > t->last)
                    t->last = at;
                t->launches++;
                c->changed = true;
            }
            break;
        }
        case EVENT_EXIT:
        case EVENT_LEAVE_APPLICATION:
            if (c->front == titleId)
                Stop(c, at);
            if (c->asleep == titleId)
                c->asleep = 0;
            break;
        case EVENT_JUMP_TO_APPLICATION:
            if (c->front != titleId)
            {
                Stop(c, at);
                Start(c, titleId, at);
            }
            break;
        case EVENT_APPLET_LAUNCH:
            // The HOME Menu starts at boot (after the shutdown event) and when an applet it closed
            // for ends, never in front of a running game: if one seems to run, its end is missing.
            if (c->front != 0 && IsHomeMenu(titleId))
            {
                c->front = 0;
                c->dropped++;
            }
            break;
        case EVENT_SHELL_CLOSE:
            if (c->front != 0)
            {
                c->asleep = c->front;
                Stop(c, at);
            }
            break;
        case EVENT_SHELL_OPEN:
            if (c->asleep != 0 && c->front == 0)
                Start(c, c->asleep, at);
            c->asleep = 0;
            break;
        case EVENT_SHUTDOWN:
            // PTM notes the time every 5 minutes, so after a crash this can be older than events
            // logged before it.
            Stop(c, at > latest ? at : latest);
            c->asleep = c->clock = 0;
            break;
        case EVENT_TIME_OLD:
            if (c->front != 0)
            {
                c->clock = c->front;
                Stop(c, at);
            }
            break;
        case EVENT_TIME_NEW:
            c->latest = at;
            if (c->clock != 0 && c->front == 0)
                Start(c, c->clock, at);
            c->clock = 0;
            break;
        default:
            break;
    }
}

// ---- playtime.txt ------------------------------------------------------------------------------

static bool ParseEvent(const char *hex, PlayEvent *e)
{
    unsigned int high, low, info;
    if (strlen(hex) != 24 || sscanf(hex, "%8x%8x%8x", &high, &low, &info) != 3)
        return false;
    e->tidHigh = high;
    e->tidLow = low;
    e->info = info;
    return true;
}

static bool LoadFrom(const char *path)
{
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return false;
    char line[160];
    bool format = false;
    while (fgets(line, sizeof(line), f) != NULL)
    {
        unsigned long long titleId;
        unsigned int minutes, launches, first, last, through;
        int format_;
        if (line[0] == '#')
            continue;
        if (sscanf(line, "version %d", &format_) == 1)
            format = format_ == FORMAT;
        else if (!format)
            continue;       // (a line before the version, or another version's: not counted on)
        else if (sscanf(line, "through %u", &through) == 1)
            s_through = through;
        else if (strncmp(line, "mark ", 5) == 0)
        {
            char hex[MARK][32];
            int  n = sscanf(line + 5, "%31s %31s %31s %31s", hex[0], hex[1], hex[2], hex[3]);
            s_markCount = 0;
            for (int i = 0; i < n; i++)
                if (ParseEvent(hex[i], &s_mark[s_markCount]))
                    s_markCount++;
        }
        else if (sscanf(line, "%16llx %u %u %u %u", &titleId, &minutes, &launches, &first, &last) == 5)
        {
            Title *t = Find((u64)titleId, true);
            if (t != NULL)
            {
                t->minutes = minutes;
                t->launches = launches;
                t->first = first;
                t->last = last;
            }
        }
    }
    fclose(f);
    if (!format)
    {
        s_count = 0;
        s_markCount = 0;
        s_through = 0;
    }
    return format;
}

static bool Save(void)
{
    FILE *f = fopen(PLAYTIME_TEMP, "w");
    if (f == NULL)
        return false;
    fprintf(f, "# Play time counted from the 3DS's play log by 3DS Achievements: title ID, minutes,\n"
               "# launches, first and last minute (since 2000). Delete this file to count again\n"
               "# from what the log still has.\n");
    fprintf(f, "version %d\nthrough %lu\nmark", FORMAT, (unsigned long)s_through);
    for (int i = 0; i < s_markCount; i++)
        fprintf(f, " %08lX%08lX%08lX", (unsigned long)s_mark[i].tidHigh, (unsigned long)s_mark[i].tidLow,
                (unsigned long)s_mark[i].info);
    fprintf(f, "\n");
    for (int i = 0; i < s_count; i++)
    {
        const Title *t = &s_titles[i];
        fprintf(f, "%016llX %lu %lu %lu %lu\n", (unsigned long long)t->titleId, (unsigned long)t->minutes,
                (unsigned long)t->launches, (unsigned long)t->first, (unsigned long)t->last);
    }
    bool ok = !ferror(f);
    if (fclose(f) != 0 || !ok)
    {
        remove(PLAYTIME_TEMP);
        return false;
    }
    remove(PLAYTIME_FILE);
    return rename(PLAYTIME_TEMP, PLAYTIME_FILE) == 0;
}

// ---- The log -----------------------------------------------------------------------------------

// Reads count events of the log, from events after its oldest (PTM goes round its ring itself).
static Result ReadLog(s32 start, s32 from, s32 count, PlayEvent *out)
{
    s32 end = 0;
    s32 index = (s32)(((u32)start + (u32)from) % LOG_MOST);
    return PTMPLAYS_GetPlayHistory(&end, (PtmPlayEvent *)out, index, count);
}

// An emulator that doesn't have the play log (Azahar answers every call with success and nothing
// in it) gives events that are all zero; PTM never logs title 0 at 2000-01-01.
static bool AllZero(const PlayEvent *events, int count)
{
    for (int i = 0; i < count; i++)
        if (events[i].tidHigh != 0 || events[i].tidLow != 0 || events[i].info != 0)
            return false;
    return true;
}

// Reads events[0..count) of the log from `from` into a new buffer (zeroed first: see AllZero).
static Result ReadEvents(s32 start, s32 from, int count, PlayEvent **events)
{
    *events = calloc(count, sizeof(PlayEvent));
    if (*events == NULL)
        return MAKERESULT(RL_PERMANENT, RS_OUTOFRESOURCE, RM_APPLICATION, RD_OUT_OF_MEMORY);
    Result res = ReadLog(start, from, count, *events);
    if (R_SUCCEEDED(res) && AllZero(*events, count))
        res = MAKERESULT(RL_PERMANENT, RS_NOTSUPPORTED, RM_APPLICATION, RD_NOT_IMPLEMENTED);
    return res;
}

// Where counting goes on in events[0..count): right after the mark (the last events counted), the
// latest place it's found; -1 if it isn't there.
static int AfterMark(const PlayEvent *events, int count)
{
    if (s_markCount == 0)
        return -1;
    for (int end = count; end >= s_markCount; end--)
        if (memcmp(&events[end - s_markCount], s_mark, s_markCount * sizeof(PlayEvent)) == 0)
            return end;
    return -1;
}

static void Minute(char *out, size_t size, u32 minute)
{
    time_t t = (time_t)PLAYTIME_SECONDS(minute);
    struct tm *tm = gmtime(&t);
    if (tm == NULL)
        snprintf(out, size, "?");
    else
        strftime(out, size, "%Y-%m-%d %H:%M", tm);
}

static int ByMinutes(const void *a, const void *b)
{
    const Title *x = a, *y = b;
    return x->minutes < y->minutes ? 1 : x->minutes > y->minutes ? -1 : 0;
}

bool PlayTime_Update(void)
{
    u64 began = osGetTime();
    s_count = s_markCount = 0;
    s_through = 0;
    bool hadFile = LoadFrom(PLAYTIME_FILE) || LoadFrom(PLAYTIME_TEMP);     // (.tmp: a save cut short)
    bool hadMark = s_markCount > 0;
    s_known = hadFile;

    FILE *log = fopen(PLAYTIME_LOG, "w");
    if (log != NULL)
        fprintf(log, "saved: %s, %d titles, counted through %lu\n", hadFile ? "yes" : "no", s_count, (unsigned long)s_through);

    s32 start = 0, size = 0;
    PlayEvent *events = NULL;
    int got = 0;
    // ptm:plays (8 characters, as srv reads names); don't wait if it isn't there.
    srvSetBlockingPolicy(true);
    Result res = ptmPlaysInit();
    srvSetBlockingPolicy(false);
    bool open = R_SUCCEEDED(res);
    if (R_SUCCEEDED(res))
        res = PTMPLAYS_GetPlayHistoryStart(&start);
    if (R_SUCCEEDED(res))
        res = PTMPLAYS_GetPlayHistorySize(&size);
    if (R_SUCCEEDED(res) && (size < 0 || size > LOG_MOST || start < 0 || start >= LOG_MOST))
        res = MAKERESULT(RL_PERMANENT, RS_INVALIDRESVAL, RM_APPLICATION, RD_OUT_OF_RANGE);

    // The end of the log first: usually what was counted last time is in it.
    int from = -1;          // where counting goes on in events
    const char *how = "";
    if (R_SUCCEEDED(res) && size > 0 && hadMark)
    {
        got = size < TAIL ? size : TAIL;
        res = ReadEvents(start, size - got, got, &events);
        from = R_SUCCEEDED(res) ? AfterMark(events, got) : -1;
        if (R_SUCCEEDED(res) && from < 0 && got < size)
        {
            free(events);
            events = NULL;
            got = 0;
        }
    }
    if (R_SUCCEEDED(res) && size > 0 && events == NULL)
    {
        got = size;
        res = ReadEvents(start, 0, got, &events);
        from = R_SUCCEEDED(res) && hadMark ? AfterMark(events, got) : -1;
    }
    if (open)
        ptmPlaysExit();
    u64 read = osGetTime() - began;

    Counter counter;
    memset(&counter, 0, sizeof(counter));
    int counted = 0;
    if (R_SUCCEEDED(res) && got > 0)
    {
        if (from >= 0)
            how = "after the last count";
        else if (hadMark)
            how = "the mark is gone (the log was cleared or replaced): events after the last count's time";
        else
            how = "first count: the whole log";
        for (int i = from >= 0 ? from : 0; i < got; i++)
            if (from >= 0 || !hadMark || PLAY_EVENT_MINUTE(events[i]) > s_through)
            {
                Count(&counter, &events[i]);
                counted++;
            }
        // Counting stops with the app itself in front (no game is), so nothing is carried over.
        PlayEvent mark[MARK];
        int markCount = got < MARK ? got : MARK;
        memcpy(mark, &events[got - markCount], markCount * sizeof(PlayEvent));
        if (markCount != s_markCount || memcmp(mark, s_mark, markCount * sizeof(PlayEvent)) != 0)
            counter.changed = true;
        memcpy(s_mark, mark, sizeof(mark));
        s_markCount = markCount;
        s_through = PLAY_EVENT_MINUTE(events[got - 1]);
        s_known = true;
    }
    free(events);

    bool saved = counter.changed && Save();
    if (log != NULL)
    {
        if (R_FAILED(res))
            fprintf(log, "play log: couldn't read it (%08lX)\n", (unsigned long)res);
        else
            fprintf(log, "play log: %ld events (start %ld), read %d in %llu ms\n", (long)size, (long)start, got,
                    (unsigned long long)read);
        if (counted > 0 || how[0] != '\0')
            fprintf(log, "counted %d events, %s: %d stretches in front, %lu minutes, %d dropped (an end missing)\n",
                    counted, how, counter.stretches, (unsigned long)counter.minutes, counter.dropped);
        fprintf(log, "saved: %s\n", !counter.changed ? "nothing new" : saved ? "yes" : "FAILED");
        Title *sorted = s_count > 0 ? malloc(s_count * sizeof(Title)) : NULL;
        if (sorted != NULL)
        {
            memcpy(sorted, s_titles, s_count * sizeof(Title));
            qsort(sorted, s_count, sizeof(Title), ByMinutes);
            for (int i = 0; i < s_count; i++)
            {
                char first[24], last[24];
                Minute(first, sizeof(first), sorted[i].first);
                Minute(last, sizeof(last), sorted[i].last);
                fprintf(log, "%016llX %lu h %02lu min, %lu launches, first %s, last %s\n",
                        (unsigned long long)sorted[i].titleId, (unsigned long)(sorted[i].minutes / 60),
                        (unsigned long)(sorted[i].minutes % 60), (unsigned long)sorted[i].launches, first, last);
            }
            free(sorted);
        }
        fprintf(log, "took %llu ms\n", (unsigned long long)(osGetTime() - began));
        fclose(log);
    }
    return R_SUCCEEDED(res);
}

bool PlayTime_Known(void)
{
    return s_known;
}

int PlayTime_Count(void)
{
    return s_count;
}

void PlayTime_At(int i, u64 *titleId, u32 *minutes, u32 *launches, u32 *lastMinute)
{
    *titleId = s_titles[i].titleId;
    *minutes = s_titles[i].minutes;
    *launches = s_titles[i].launches;
    *lastMinute = s_titles[i].last;
}
