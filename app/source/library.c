// The games in the order the sections show them (ui.h): when each was last played, g_games sorted
// by it (Home shows the first HOME_GAMES), and the Library's list: every game sorted, filtered and
// searched.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "chars.h"
#include "games.h"
#include "played.h"
#include "playtime.h"
#include "ui.h"

u64  g_lastPlayed[MAX_GAMES];
u32  g_playMinutes[MAX_GAMES];
static bool s_launched[MAX_GAMES];      // (in g_games' order: started at least once, by the log)
int  g_library[MAX_GAMES];
int  g_libraryCount;
int  g_librarySelected;
int  g_libraryTop;
int  g_librarySort = SORT_RECENT, g_libraryShow = SHOW_ALL;
char g_libraryQuery[32];
bool g_sortOpen;
int  g_sortCursor;

// ---- Last played ---------------------------------------------------------------------------------

static bool Plausible(u64 seconds)
{
    return seconds >= PLAYED_EARLIEST && seconds < PLAYED_LATEST;
}

// Sorts g_games by when they were last played, most recent first (ones never played after, in the
// order Games_Scan gave them: by title).
void Library_SortGames(void)
{
    bool known = PlayTime_Known();
    for (int i = 0; i < g_gameCount; i++)
    {
        u64 t = Games_LastPlayed(g_games[i].titleId);
        g_lastPlayed[i] = Plausible(t) ? t : 0;
        g_playMinutes[i] = known ? 0 : PLAY_MINUTES_UNKNOWN;
        s_launched[i] = false;
    }
    // The play log's times, each release's added to its game.
    for (int k = 0; known && k < PlayTime_Count(); k++)
    {
        u64 titleId, folder;
        u32 minutes, launches, last;
        PlayTime_At(k, &titleId, &minutes, &launches, &last);
        folder = Games_FolderOf(titleId);
        for (int i = 0; i < g_gameCount; i++)
            if (g_games[i].titleId == folder)
            {
                g_playMinutes[i] += minutes;
                s_launched[i] |= launches > 0;
                u64 t = last != 0 ? PLAYTIME_SECONDS(last) : 0;
                if (Plausible(t) && t > g_lastPlayed[i])
                    g_lastPlayed[i] = t;
            }
    }
    // Insertion sort: stable, and there are only MAX_GAMES of them.
    for (int i = 1; i < g_gameCount; i++)
    {
        Game game = g_games[i];
        u64  t = g_lastPlayed[i];
        u32  minutes = g_playMinutes[i];
        bool launched = s_launched[i];
        int  j = i;
        while (j > 0 && g_lastPlayed[j - 1] < t)
        {
            g_games[j] = g_games[j - 1];
            g_lastPlayed[j] = g_lastPlayed[j - 1];
            g_playMinutes[j] = g_playMinutes[j - 1];
            s_launched[j] = s_launched[j - 1];
            j--;
        }
        g_games[j] = game;
        g_lastPlayed[j] = t;
        g_playMinutes[j] = minutes;
        s_launched[j] = launched;
    }
}

void Ui_PlayTime(int game, char *out, size_t size)
{
    u32 minutes = game >= 0 && game < g_gameCount ? g_playMinutes[game] : PLAY_MINUTES_UNKNOWN;
    if (minutes == PLAY_MINUTES_UNKNOWN)
        snprintf(out, size, "%s", "");
    else if (minutes == 0)
        snprintf(out, size, "%s", s_launched[game] ? "Under a minute" : "None yet");
    else if (minutes < 60)
        snprintf(out, size, "%lu min", (unsigned long)minutes);
    else if (minutes % 60 == 0)
        snprintf(out, size, "%lu h", (unsigned long)(minutes / 60));
    else
        snprintf(out, size, "%lu h %lu min", (unsigned long)(minutes / 60), (unsigned long)(minutes % 60));
}

void Ui_LastPlayed(int game, char *out, size_t size)
{
    static const char *const MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    u64 when = game >= 0 && game < g_gameCount ? g_lastPlayed[game] : 0;
    u64 now = (u64)time(NULL);          // (by the 3DS's clock, like played.txt)
    if (when == 0)
    {
        snprintf(out, size, "Not yet");
        return;
    }
    long days = (long)(now / 86400) - (long)(when / 86400);
    if (days <= 0)
        snprintf(out, size, "Today");
    else if (days == 1)
        snprintf(out, size, "Yesterday");
    else if (days < 7)
        snprintf(out, size, "%ld days ago", days);
    else
    {
        // The 3DS's clock is local time, so these are already the date it showed.
        time_t t = (time_t)when, n = (time_t)now;
        struct tm then = *gmtime(&t);
        int year = gmtime(&n)->tm_year;
        if (then.tm_year == year)
            snprintf(out, size, "%s %d", MONTHS[then.tm_mon % 12], then.tm_mday);
        else
            snprintf(out, size, "%s %d, %d", MONTHS[then.tm_mon % 12], then.tm_mday, then.tm_year + 1900);
    }
}

// ---- The Library's list --------------------------------------------------------------------------

const char *Ui_SortName(int sort)
{
    static const char *const NAMES[SORT_COUNT] = { "Recently played", "Name", "Most complete", "Least complete", "Most points" };
    return sort >= 0 && sort < SORT_COUNT ? NAMES[sort] : "";
}

const char *Ui_ShowName(int show)
{
    static const char *const NAMES[SHOW_COUNT] = { "All games", "In progress", "Not started", "Completed" };
    return show >= 0 && show < SHOW_COUNT ? NAMES[show] : "";
}

static bool Complete(const Game *g)
{
    return g->total > 0 && g->unlocked >= g->total;
}

static bool Shown(const Game *g)
{
    switch (g_libraryShow)
    {
        case SHOW_IN_PROGRESS:  return g->unlocked > 0 && !Complete(g);
        case SHOW_NOT_STARTED:  return g->unlocked == 0;
        case SHOW_COMPLETE:     return Complete(g);
        default:                return true;
    }
}

// The text's letters in lower case: ASCII and the accented capitals of Windows-1252 (the app's
// text, chars.h).
static unsigned char Lower(unsigned char c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7))
        return c + 32;
    return c;
}

static bool Matches(const char *title, const char *query)
{
    if (query[0] == '\0')
        return true;
    for (const char *t = title; *t != '\0'; t++)
    {
        size_t k = 0;
        while (query[k] != '\0' && t[k] != '\0' && Lower((unsigned char)t[k]) == Lower((unsigned char)query[k]))
            k++;
        if (query[k] == '\0')
            return true;
    }
    return false;
}

// How much of a game is done, in thousandths (0 without achievements).
static int Done(const Game *g)
{
    return g->total > 0 ? (int)((long long)g->unlocked * 1000 / g->total) : 0;
}

static int CompareTitles(const Game *a, const Game *b)
{
    for (size_t k = 0;; k++)
    {
        unsigned char x = Lower((unsigned char)a->title[k]), y = Lower((unsigned char)b->title[k]);
        if (x != y || x == '\0')
            return (int)x - (int)y;
    }
}

static int CompareLibrary(const void *pa, const void *pb)
{
    int ia = *(const int *)pa, ib = *(const int *)pb;
    const Game *a = &g_games[ia], *b = &g_games[ib];
    int c = 0;
    switch (g_librarySort)
    {
        case SORT_RECENT:       c = g_lastPlayed[ia] < g_lastPlayed[ib] ? 1 : g_lastPlayed[ia] > g_lastPlayed[ib] ? -1 : 0; break;
        case SORT_MOST_DONE:    c = Done(b) - Done(a); break;
        case SORT_LEAST_DONE:   c = Done(a) - Done(b); break;
        case SORT_POINTS:       c = b->earned - a->earned; break;
        default:                break;
    }
    if (c == 0)
        c = CompareTitles(a, b);
    return c != 0 ? c : ia - ib;
}

void Library_Update(void)
{
    int keep = g_librarySelected >= 0 && g_librarySelected < g_libraryCount ? g_library[g_librarySelected] : -1;
    g_libraryCount = 0;
    for (int i = 0; i < g_gameCount; i++)
        if (Shown(&g_games[i]) && Matches(g_games[i].title, g_libraryQuery))
            g_library[g_libraryCount++] = i;
    qsort(g_library, (size_t)g_libraryCount, sizeof(g_library[0]), CompareLibrary);

    // The game highlighted stays highlighted if it's still there.
    g_librarySelected = 0;
    for (int k = 0; k < g_libraryCount; k++)
        if (g_library[k] == keep)
            g_librarySelected = k;
    g_libraryTop = 0;
}

void Library_SetQuery(const char *utf8)
{
    // The keyboard's text is UTF-8; the app's is Windows-1252 (chars.h), trimmed.
    char text[sizeof(g_libraryQuery)];
    Chars_FromUtf8(text, sizeof(text), utf8, utf8 + strlen(utf8));
    char *start = text, *end = text + strlen(text);
    while (*start == ' ')
        start++;
    while (end > start && end[-1] == ' ')
        end--;
    *end = '\0';
    snprintf(g_libraryQuery, sizeof(g_libraryQuery), "%s", start);
}
