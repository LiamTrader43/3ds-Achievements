#include "store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "rewards.h"
#include "theme_loader.h"

#define PURCHASES_PATH  "/achievements/purchases.txt"
#define PURCHASES_TEMP  PURCHASES_PATH ".tmp"
#define LINE_CHARS      96
#define FILE_CAPACITY   8192                // purchases.txt is rewritten whole only below this
#define THEMES_DIR      "/achievements/themes"
#define LIST_PATH       STORE_DIR "/items.txt"
#define LIST_MOST       16384               // the list is read up to this size
#define ID_MOST         31
#define NAME_MOST       47
#define DESCRIPTION_MOST 191
#define THEME_MOST      15

// What's for sale: /achievements/store/items.txt (the repository's achievements/store/items.txt),
// a line per item,
//     <ID> <price> <kind> <value> <name> | <description>
// e.g. "THEME_DS 100 theme ds DS theme | The app in the style of the original DS menu." The ID
// is saved in purchases.txt, so it never changes once the item is sold. The only kind so far is
// "theme" (value: the theme's id; its file is /achievements/store/<id>.theme). A line of a kind
// this app doesn't know, or a theme it can't load (made for another version of the app, or not
// downloaded yet), isn't shown, unless it was bought already.
//
// What unlocks an item can follow its value, as one word: "complete:<TitleID>" (that game with
// every achievement unlocked), "complete:<number>" (that many games, 1-99) or "complete:any" (one
// game). Until then it's shown locked and can't be bought. A word there with a ':' this app doesn't
// know makes the line one it leaves out (so a name can't start with such a word).
#ifdef STORE_ITEMS                          // (a PC test can bring its own list: ITEMS[])
#define MAX_ITEMS   ((int)(sizeof(ITEMS) / sizeof(*ITEMS)))
#else
#define MAX_ITEMS   64

typedef struct
{
    char id[ID_MOST + 1];
    char name[NAME_MOST + 1];
    char description[DESCRIPTION_MOST + 1];
    char theme[THEME_MOST + 1];
} ItemText;

static ItemText s_text[MAX_ITEMS];
#endif

static StoreItem s_items[MAX_ITEMS];
static bool      s_owned[MAX_ITEMS];
static u64       s_needGame[MAX_ITEMS];     // what unlocks each item: a game to finish (its title ID),
static int       s_needGames[MAX_ITEMS];    // or a number of games (0 and 0: nothing)
static char      s_needsText[MAX_ITEMS][80];
static int       s_count;
static const Game *s_games;
static int       s_gameCount;

// A line without its line ending and the spaces around it.
static char *Trim(char *line)
{
    while (*line == ' ' || *line == '\t')
        line++;
    size_t length = strlen(line);
    while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r' || line[length - 1] == ' ' || line[length - 1] == '\t'))
        line[--length] = '\0';
    return line;
}

static int Find(const char *id)
{
    for (int i = 0; i < s_count; i++)
        if (strcmp(s_items[i].id, id) == 0)
            return i;
    return -1;
}

static bool CharsOk(const char *text, size_t most, bool upper)
{
    size_t length = strlen(text);
    if (length == 0 || length > most)
        return false;
    for (const char *c = text; *c != '\0'; c++)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-' || (upper && *c >= 'A' && *c <= 'Z')))
            return false;
    return true;
}

// Where a theme's store file is: /achievements/store/<theme>.theme.
static void StorePath(const char *theme, char *path, size_t capacity)
{
    snprintf(path, capacity, STORE_DIR "/%s.theme", theme);
}

// Whether this app can use the theme in its store file (it's here, and it's that theme, made for
// this app's theme API).
static bool ThemeUsable(const char *theme)
{
    char path[64], why[64];
    ThemeInfo info;
    StorePath(theme, path, sizeof(path));
    return ThemeLoader_Info(path, &info, why, sizeof(why)) && strncmp(info.id, theme, sizeof(info.id)) == 0;
}

#ifndef STORE_ITEMS
// What unlocks the item, if the word after its value says ("complete:..."): *game or *games set and
// *text moved past it. True if there's no such word or it's one this app knows.
static bool Condition(char **text, u64 *game, int *games)
{
    char *p = *text;
    while (*p == ' ' || *p == '\t')
        p++;
    char *end = p;
    while (*end != '\0' && *end != ' ' && *end != '\t')
        end++;
    char *colon = memchr(p, ':', (size_t)(end - p));
    if (colon == NULL)
        return true;                                // (the name's first word)
    size_t n = (size_t)(end - colon - 1);
    if (colon - p != 8 || strncmp(p, "complete", 8) != 0 || n == 0)
        return false;
    const char *value = colon + 1;
    bool hex = n == 16, digits = n <= 2;
    for (size_t k = 0; k < n; k++)
    {
        char c = value[k];
        hex = hex && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'));
        digits = digits && c >= '0' && c <= '9';
    }
    if (n == 3 && strncmp(value, "any", 3) == 0)
        *games = 1;
    else if (hex && strtoull(value, NULL, 16) != 0)
        *game = strtoull(value, NULL, 16);
    else if (digits && atoi(value) >= 1)
        *games = atoi(value);
    else
        return false;
    *text = end;
    return true;
}

// Takes the next word of *text (ended by a space or a tab) and moves past it.
static char *Word(char **text)
{
    char *p = *text;
    while (*p == ' ' || *p == '\t')
        p++;
    char *word = p;
    while (*p != '\0' && *p != ' ' && *p != '\t')
        p++;
    if (*p != '\0')
        *p++ = '\0';
    *text = p;
    return word;
}

// Reads one line of the list into item i. False if it isn't a whole line or not one for sale here.
static bool ParseItem(char *line, int i)
{
    ItemText *t = &s_text[i];
    char *rest = line, *end;
    const char *id = Word(&rest), *priceText = Word(&rest), *kind = Word(&rest), *value = Word(&rest);
    long price = strtol(priceText, &end, 10);
    if (!CharsOk(id, ID_MOST, true) || Find(id) >= 0 || priceText[0] < '0' || priceText[0] > '9' || *end != '\0' ||
        price > PLAY_COINS_MAX || strcmp(kind, "theme") != 0 || !CharsOk(value, THEME_MOST, false))
        return false;
    u64 game = 0;
    int games = 0;
    if (!Condition(&rest, &game, &games))
        return false;

    char *bar = strchr(rest, '|');
    if (bar != NULL)
        *bar = '\0';
    const char *name = Trim(rest), *description = bar != NULL ? Trim(bar + 1) : "";
    if (name[0] == '\0' || strlen(name) > NAME_MOST || strlen(description) > DESCRIPTION_MOST)
        return false;

    strcpy(t->id, id);
    strcpy(t->name, name);
    strcpy(t->description, description);
    strcpy(t->theme, value);
    s_items[i] = (StoreItem){ t->id, t->name, t->description, (int)price, NULL, t->theme };
    s_needGame[i] = game, s_needGames[i] = games;
    return true;
}
#endif

// What's for sale: the list's lines that make items (theme items whose theme can be used are
// checked after the purchases are read).
static void ReadList(void)
{
    s_count = 0;
    memset(s_needGame, 0, sizeof(s_needGame));
    memset(s_needGames, 0, sizeof(s_needGames));
#ifdef STORE_ITEMS
    for (int i = 0; i < MAX_ITEMS && ITEMS[i].id != NULL; i++)
        s_items[s_count++] = ITEMS[i];
#else
    static char list[LIST_MOST + 1];
    FILE *f = fopen(LIST_PATH, "rb");
    if (f == NULL)
        return;
    size_t size = fread(list, 1, LIST_MOST, f);
    fclose(f);
    list[size] = '\0';
    for (char *line = list; line != NULL && *line != '\0' && s_count < MAX_ITEMS;)
    {
        char *next = strchr(line, '\n');
        if (next != NULL)
            *next++ = '\0';
        char *text = Trim(line);
        if (text[0] != '#' && text[0] != '\0' && ParseItem(text, s_count))
            s_count++;
        line = next;
    }
#endif
}

void Store_Load(void)
{
    char line[LINE_CHARS];

    ReadList();
    memset(s_owned, 0, sizeof(s_owned));
    FILE *f = fopen(PURCHASES_PATH, "r");
    if (f != NULL)
    {
        while (fgets(line, sizeof(line), f) != NULL)
        {
            char *id = Trim(line);
            int   i = id[0] != '#' ? Find(id) : -1;     // IDs no longer for sale are left alone
            if (i >= 0)
                s_owned[i] = true;
        }
        fclose(f);
    }

    // Themes this app can't use are left out, unless they were bought.
    int kept = 0;
    for (int i = 0; i < s_count; i++)
    {
        if (s_items[i].theme != NULL && !s_owned[i] && !ThemeUsable(s_items[i].theme))
            continue;
        s_items[kept] = s_items[i];
        s_owned[kept] = s_owned[i];
        s_needGame[kept] = s_needGame[i], s_needGames[kept] = s_needGames[i];
#ifndef STORE_ITEMS
        if (kept != i)
        {
            s_text[kept] = s_text[i];
            s_items[kept] = (StoreItem){ s_text[kept].id, s_text[kept].name, s_text[kept].description, s_items[i].price,
                                         NULL, s_text[kept].theme };
        }
#endif
        kept++;
    }
    s_count = kept;
}

// Where item i's theme goes.
static void ThemePath(int i, char *path, size_t capacity)
{
    snprintf(path, capacity, THEMES_DIR "/%s.theme", s_items[i].theme);
}

static u8 s_buffer[2][4096];

// Whether files a and b are both there and hold the same bytes.
static bool SameFile(const char *a, const char *b)
{
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    bool same = fa != NULL && fb != NULL;
    while (same)
    {
        size_t na = fread(s_buffer[0], 1, sizeof(s_buffer[0]), fa), nb = fread(s_buffer[1], 1, sizeof(s_buffer[1]), fb);
        same = na == nb && memcmp(s_buffer[0], s_buffer[1], na) == 0;
        if (na < sizeof(s_buffer[0]))
            break;
    }
    if (fa != NULL)
        fclose(fa);
    if (fb != NULL)
        fclose(fb);
    return same;
}

// Copies item i's theme from its store file to path: written to path + ".tmp" first, then put in
// place of path, so nothing is left half-written.
static Result InstallTheme(int i, const char *path)
{
    char from[64], temp[72];
    StorePath(s_items[i].theme, from, sizeof(from));
    FILE *in = fopen(from, "rb");
    if (in == NULL)
        return STORE_FILE_MISSING;
    if (!ThemeUsable(s_items[i].theme))
    {
        fclose(in);
        return STORE_FILE_DAMAGED;
    }
    mkdir(THEMES_DIR, 0777);
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    FILE *out = fopen(temp, "wb");
    bool  ok = out != NULL;
    size_t n;
    while (ok && (n = fread(s_buffer[0], 1, sizeof(s_buffer[0]), in)) > 0)
        ok = fwrite(s_buffer[0], 1, n, out) == n;
    ok = ok && !ferror(in);
    fclose(in);
    if (out != NULL)
        ok = fclose(out) == 0 && ok;
    if (ok)
    {
        remove(path);
        ok = rename(temp, path) == 0;
    }
    if (!ok)
    {
        remove(temp);
        return STORE_FILE_WRITE;
    }
    return 0;
}

void Store_Restore(void)
{
    for (int i = 0; i < s_count; i++)
    {
        char path[64], from[64];
        if (!s_owned[i] || s_items[i].theme == NULL || !ThemeUsable(s_items[i].theme))
            continue;               // (without a store file it can use, it's put back once that arrives)
        ThemePath(i, path, sizeof(path));
        StorePath(s_items[i].theme, from, sizeof(from));
        if (!SameFile(path, from))
            InstallTheme(i, path);  // gone, or the theme was updated
    }
}

void Store_SetGames(const Game *games, int count)
{
    s_games = games, s_gameCount = count;
}

static bool Finished(const Game *g)
{
    return g->total > 0 && g->unlocked >= g->total;
}

// The game with this title ID (its own, or one of its other releases'), or NULL.
static const Game *GameById(u64 titleId)
{
    for (int i = 0; i < s_gameCount; i++)
    {
        if (s_games[i].titleId == titleId)
            return &s_games[i];
        for (int r = 0; r < s_games[i].releaseCount && r < MAX_RELEASES; r++)
            if (s_games[i].releases[r] == titleId)
                return &s_games[i];
    }
    return NULL;
}

bool Store_Lock(int i, StoreLock *lock)
{
    memset(lock, 0, sizeof(*lock));
    if (i < 0 || i >= s_count)
        return false;
    bool done = true;
    if (s_needGame[i] != 0)
    {
        const Game *g = GameById(s_needGame[i]);
        lock->kind = STORE_LOCK_GAME, lock->titleId = s_needGame[i];
        lock->game = g != NULL ? g->title : NULL;
        lock->done = g != NULL ? g->unlocked : 0, lock->of = g != NULL ? g->total : 0;
        done = g != NULL && Finished(g);
    }
    else if (s_needGames[i] > 0)
    {
        int finished = 0;
        for (int k = 0; k < s_gameCount; k++)
            finished += Finished(&s_games[k]);
        lock->kind = STORE_LOCK_GAMES, lock->games = s_needGames[i];
        lock->done = finished, lock->of = s_needGames[i];
        done = finished >= s_needGames[i];
    }
    return !s_owned[i] && !done;
}

const char *Store_Needs(int i)
{
    StoreLock lock;
    if (!Store_Lock(i, &lock))
        return NULL;
    char *text = s_needsText[i];
    if (lock.kind == STORE_LOCK_GAME && lock.game != NULL)
        snprintf(text, sizeof(s_needsText[i]), "100%% %s to unlock", lock.game);
    else if (lock.kind == STORE_LOCK_GAME)
        snprintf(text, sizeof(s_needsText[i]), "100%% another game to unlock");
    else if (lock.games == 1)
        snprintf(text, sizeof(s_needsText[i]), "100%% any game to unlock");
    else
        snprintf(text, sizeof(s_needsText[i]), "100%% %d games to unlock (%d so far)", lock.games, lock.done);
    return text;
}

int Store_Count(void)
{
    return s_count;
}

const StoreItem *Store_Item(int i)
{
    return i >= 0 && i < s_count ? &s_items[i] : NULL;
}

bool Store_Owned(int i)
{
    return i >= 0 && i < s_count && s_owned[i];
}

bool Store_OwnedId(const char *id)
{
    return Store_Owned(Find(id));
}

int Store_OwnedCount(void)
{
    int count = 0;
    for (int i = 0; i < s_count; i++)
        count += s_owned[i];
    return count;
}

// Adds id at the end of purchases.txt (starting the file with a comment).
static bool Append(const char *id)
{
    FILE *f = fopen(PURCHASES_PATH, "r");
    bool  exists = f != NULL;
    if (f != NULL)
        fclose(f);

    f = fopen(PURCHASES_PATH, "a");
    if (f == NULL)
        return false;
    if (!exists)
        fprintf(f, "# Bought in the 3DS Achievements store, one item per line\n");
    fprintf(f, "%s\n", id);
    return fclose(f) == 0;
}

// Takes every line that is id out of purchases.txt (the file is written whole to a new one,
// then put in place of the old).
static bool Remove(const char *id)
{
    static char text[FILE_CAPACITY];
    char  line[LINE_CHARS];
    size_t length = 0;

    FILE *f = fopen(PURCHASES_PATH, "r");
    if (f == NULL)
        return false;
    while (fgets(line, sizeof(line), f) != NULL)
    {
        char copy[LINE_CHARS];
        memcpy(copy, line, sizeof(copy));
        if (strcmp(Trim(copy), id) == 0)
            continue;
        size_t n = strlen(line);
        if (length + n >= sizeof(text))
        {
            fclose(f);
            return false;
        }
        memcpy(text + length, line, n);
        length += n;
    }
    fclose(f);

    f = fopen(PURCHASES_TEMP, "w");
    if (f == NULL)
        return false;
    bool ok = fwrite(text, 1, length, f) == length;
    ok = fclose(f) == 0 && ok;
    if (!ok)
    {
        remove(PURCHASES_TEMP);
        return false;
    }
    remove(PURCHASES_PATH);
    return rename(PURCHASES_TEMP, PURCHASES_PATH) == 0;
}

Result Store_Buy(int i, int *coins)
{
    *coins = -1;
    if (i < 0 || i >= s_count)
        return MAKERESULT(RL_PERMANENT, RS_INVALIDARG, RM_APPLICATION, RD_OUT_OF_RANGE);
    if (s_owned[i])
        return 0;
    StoreLock lock;
    if (Store_Lock(i, &lock))
        return STORE_LOCKED;

    // Enough coins? Then saved as bought before they're taken: if anything goes wrong after,
    // the worst is an item got for nothing, never coins spent on nothing. (A free item takes none.)
    bool isFree = s_items[i].price == 0;
    Result res = isFree ? 0 : Rewards_Coins(coins);
    if (R_FAILED(res))
        return res;
    if (!isFree && *coins < s_items[i].price)
        return REWARDS_NOT_ENOUGH;

    // What it installs goes in place first: nothing is spent on an item that can't be given.
    char path[64] = "";
    if (s_items[i].theme != NULL)
    {
        ThemePath(i, path, sizeof(path));
        res = InstallTheme(i, path);
        if (R_FAILED(res))
            return res;
    }
    if (!Append(s_items[i].id))
    {
        if (path[0] != '\0')
            remove(path);
        return STORE_NOT_SAVED;
    }
    res = isFree ? 0 : Rewards_Spend(s_items[i].price, coins);
    if (R_FAILED(res))
    {
        Remove(s_items[i].id);
        if (path[0] != '\0')
            remove(path);
        return res;
    }
    s_owned[i] = true;
    return 0;
}
