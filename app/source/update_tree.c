#include "update_tree.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hero.h"
#include "icons.h"

#define TROPHY_SIZE         9216u
#define DEFINITIONS_MAX     65536u      // what the tracker can read (achievements.c FILE_CAPACITY)
#define VERSION_MAX         1024u       // the same for version.txt (another release of a game)
#define SMDH_BYTES          0x36C0u     // title.smdh: a game's SMDH (games.c SMDH_SIZE)
#define FOLDER_PREFIX       "achievements/"
#define GAMES_PREFIX        FOLDER_PREFIX "games/"      // the games' folders (before 2026-11-21: in achievements/)
#define STORE_PREFIX        FOLDER_PREFIX UPDATE_STORE_FOLDER "/"

static bool IsHex(const char *text, int count)
{
    for (int i = 0; i < count; i++)
        if (!isxdigit((unsigned char)text[i]))
            return false;
    return true;
}

// Points just past the ':' after "key" inside [from, to), or NULL.
static const char *FindValue(const char *from, const char *to, const char *key)
{
    char   quoted[16];
    size_t length = (size_t)snprintf(quoted, sizeof(quoted), "\"%s\"", key);

    for (const char *p = from; p != NULL && p + length <= to; p = strchr(p + 1, '"'))
    {
        if (strncmp(p, quoted, length) != 0)
            continue;
        p += length;
        while (p < to && (*p == ' ' || *p == ':'))
            p++;
        return p < to ? p : NULL;
    }
    return NULL;
}

// Copies a quoted value into out. False if it doesn't fit.
static bool ReadString(const char *value, char *out, size_t capacity)
{
    if (value == NULL || *value != '"')
        return false;
    value++;
    const char *end = strchr(value, '"');
    if (end == NULL || (size_t)(end - value) >= capacity)
        return false;
    memcpy(out, value, (size_t)(end - value));
    out[end - value] = '\0';
    return true;
}

static bool SizeAllowed(const char *name, uint32_t size)
{
    if (strcmp(name, "hero.bin") == 0)
        return size == HERO_BYTES || size == HERO_SCREEN_BYTES;    // with 3D margins, or from before
    if (strcmp(name, "trophy.bin") == 0)
        return size == TROPHY_SIZE;
    if (strcmp(name, "definitions.txt") == 0)
        return size > 0 && size <= DEFINITIONS_MAX;
    if (strcmp(name, "version.txt") == 0)
        return size > 0 && size <= VERSION_MAX;
    if (strcmp(name, "icons.bin") == 0)         // at least one picture, at most what the readers take
        return size >= ICONS_HEADER_BYTES + ICONS_ENTRY_BYTES + ICONS_PICTURE_BYTES && size <= ICONS_FILE_MOST;
    if (strcmp(name, "title.smdh") == 0)        // the game's icon and title, for a card without the game
        return size == SMDH_BYTES;
    return false;
}

// A store file's name: the list (items.txt), a theme's <name>.theme or its picture <name>.png, name 1-15 of a-z 0-9 _ -
// (store.c's rule).
bool UpdateTree_StoreName(const char *name)
{
    size_t length = strlen(name);
    if (strcmp(name, "items.txt") == 0)
        return true;
    // <name>.theme, or its picture <name>.png (preview.h); name 1-15 of a-z 0-9 _ -.
    size_t suffix = length > 6 && strcmp(name + length - 6, ".theme") == 0 ? 6 :
                    length > 4 && strcmp(name + length - 4, ".png") == 0 ? 4 : 0;
    if (suffix == 0 || length - suffix < 1 || length - suffix > 15)
        return false;
    for (size_t i = 0; i < length - suffix; i++)
        if (!((name[i] >= 'a' && name[i] <= 'z') || (name[i] >= '0' && name[i] <= '9') || name[i] == '_' || name[i] == '-'))
            return false;
    return true;
}

int UpdateTree_Parse(const char *json, UpdateFile *files, int capacity)
{
    const char *end = json + strlen(json);
    int         count = 0;

    const char *truncated = FindValue(json, end, "truncated");
    if (truncated != NULL && strncmp(truncated, "true", 4) == 0)
        return -1;

    const char *entry = strstr(json, "\"path\"");
    while (entry != NULL && count < capacity)
    {
        const char *next = strstr(entry + 6, "\"path\"");
        const char *limit = next != NULL ? next : end;
        char        path[96], sha[41];

        const char *size = FindValue(entry, limit, "size");
        const size_t storePrefix = strlen(STORE_PREFIX);
        bool listed = ReadString(FindValue(entry, limit, "path"), path, sizeof(path)) &&
                      ReadString(FindValue(entry, limit, "sha"), sha, sizeof(sha)) &&
                      size != NULL && strlen(sha) == 40 && IsHex(sha, 40);
        uint32_t bytes = size != NULL ? (uint32_t)strtoul(size, NULL, 10) : 0;
        UpdateFile *f = &files[count];
        bool legacy = strncmp(path, GAMES_PREFIX, strlen(GAMES_PREFIX)) != 0;
        const size_t prefix = strlen(legacy ? FOLDER_PREFIX : GAMES_PREFIX);
        if (listed && strncmp(path, FOLDER_PREFIX, strlen(FOLDER_PREFIX)) == 0 && strlen(path) > prefix + 17 &&
            path[prefix + 16] == '/' && IsHex(path + prefix, 16))
        {
            const char *name = path + prefix + 17;
            if (strchr(name, '/') == NULL && strlen(name) < sizeof(f->name) && SizeAllowed(name, bytes))
            {
                for (int i = 0; i < 16; i++)
                    f->titleId[i] = (char)toupper((unsigned char)path[prefix + i]);
                f->titleId[16] = '\0';
                strcpy(f->name, name);
                strcpy(f->sha, sha);
                f->size = bytes;
                f->store = false;
                f->legacy = legacy;
                f->wanted = false;
                // The same file listed both ways: the one in achievements/games/ counts.
                int same = -1;
                for (int i = 0; i < count && same < 0; i++)
                    if (!files[i].store && strcmp(files[i].titleId, f->titleId) == 0 && strcmp(files[i].name, name) == 0)
                        same = i;
                if (same < 0)
                    count++;
                else if (files[same].legacy && !legacy)
                    files[same] = *f;
            }
        }
        else if (listed && strncmp(path, STORE_PREFIX, storePrefix) == 0 && UpdateTree_StoreName(path + storePrefix) &&
                 bytes > 0 && bytes <= UPDATE_STORE_MOST)
        {
            strcpy(f->titleId, UPDATE_STORE_FOLDER);
            strcpy(f->name, path + storePrefix);
            strcpy(f->sha, sha);
            f->size = bytes;
            f->store = true;
            f->legacy = false;
            f->wanted = false;
            count++;
        }
        entry = next;
    }
    return count;
}

// ---- SHA-1

typedef struct
{
    uint32_t state[5];
    uint64_t length;
    uint8_t  block[64];
    uint32_t used;
} Sha1;

static uint32_t Rotate(uint32_t value, int bits)
{
    return (value << bits) | (value >> (32 - bits));
}

static void Sha1_Block(Sha1 *s, const uint8_t *data)
{
    uint32_t w[80];

    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)data[i * 4] << 24 | (uint32_t)data[i * 4 + 1] << 16 | (uint32_t)data[i * 4 + 2] << 8 | data[i * 4 + 3];
    for (int i = 16; i < 80; i++)
        w[i] = Rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    uint32_t a = s->state[0], b = s->state[1], c = s->state[2], d = s->state[3], e = s->state[4];
    for (int i = 0; i < 80; i++)
    {
        uint32_t f, k;
        if (i < 20)         { f = (b & c) | (~b & d);           k = 0x5A827999; }
        else if (i < 40)    { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
        else if (i < 60)    { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
        else                { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
        uint32_t t = Rotate(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = Rotate(b, 30);
        b = a;
        a = t;
    }
    s->state[0] += a;
    s->state[1] += b;
    s->state[2] += c;
    s->state[3] += d;
    s->state[4] += e;
}

static void Sha1_Add(Sha1 *s, const uint8_t *data, size_t size)
{
    s->length += size;
    while (size > 0)
    {
        if (s->used == 0 && size >= 64)
        {
            Sha1_Block(s, data);
            data += 64;
            size -= 64;
            continue;
        }
        size_t take = 64 - s->used < size ? 64 - s->used : size;
        memcpy(s->block + s->used, data, take);
        s->used += (uint32_t)take;
        data += take;
        size -= take;
        if (s->used == 64)
        {
            Sha1_Block(s, s->block);
            s->used = 0;
        }
    }
}

bool UpdateTree_Matches(const uint8_t *data, uint32_t size, const char *sha)
{
    Sha1 s = { { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 }, 0, { 0 }, 0 };
    char header[32];
    int  headerSize = snprintf(header, sizeof(header), "blob %lu", (unsigned long)size) + 1;    // with its '\0'

    Sha1_Add(&s, (const uint8_t *)header, (size_t)headerSize);
    Sha1_Add(&s, data, size);

    uint64_t bits = s.length * 8;
    static const uint8_t one = 0x80, zero = 0;
    Sha1_Add(&s, &one, 1);
    while (s.used != 56)
        Sha1_Add(&s, &zero, 1);
    uint8_t tail[8];
    for (int i = 0; i < 8; i++)
        tail[i] = (uint8_t)(bits >> (56 - 8 * i));
    Sha1_Add(&s, tail, 8);

    char text[41];
    for (int i = 0; i < 5; i++)
        snprintf(text + i * 8, 9, "%08lx", (unsigned long)s.state[i]);
    return strcasecmp(text, sha) == 0;
}
