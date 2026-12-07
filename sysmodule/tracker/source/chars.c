#include "chars.h"

#include <string.h>

// Bytes 0x80 to 0x9F in Windows-1252 (0: nothing); from 0xA0 on, each byte is its Unicode character.
static const uint16_t MARKS[32] =
{
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
};

// Bytes 0x80 to 0xFF as plain ASCII.
static const char PLAIN[129] =
    "E.'f\".++^%S<O.Z..''\"\"---~ s>o.zY" " !cLoY|S ca<--r-o+23'uP.,1o>113?"
    "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";

// Letters Windows-1252 doesn't have, without their accents ('.': none): U+0100 to U+017F, then U+1E00 to
// U+1EFF.
static const char LATIN[129] =
    "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
    "lLlNnNnNnnNnOoOoOo..RrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
static const char LATIN_MORE[257] =
    "AaBbBbBbCcDdDdDdDdDdEeEeEeEeEeFfGgHhHhHhHhHhIiIiKkKkKkLlLlLlLlMm"
    "MmMmNnNnNnNnOoOoOoOoPpPpRrRrRrRrSsSsSsSsSsTtTtTtTtUuUuUuUuUuVvVv"
    "WwWwWwWwWwXxXxYyZzZzZzhtwyas..S.AaAaAaAaAaAaAaAaAaAaAaAaEeEeEeEe"
    "EeEeEeEeIiIiOoOoOoOoOoOoOoOoOoOoOoOoUuUuUuUuUuUuUuYyYyYyYy......";

// Others: the character, and what's written for it.
static const struct { uint16_t code; char text[6]; } OTHERS[] =
{
    { 0x01A0, "O" }, { 0x01A1, "o" }, { 0x01AF, "U" }, { 0x01B0, "u" }, { 0x0218, "S" }, { 0x0219, "s" }, { 0x021A, "T" }, { 0x021B, "t" },
    { 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2015, "\x97" }, { 0x201B, "'" }, { 0x201F, "\"" },
    { 0x2024, "." }, { 0x2025, ".." }, { 0x2027, "\xB7" }, { 0x2032, "'" }, { 0x2033, "\"" }, { 0x2043, "-" }, { 0x2044, "/" },
    { 0x2116, "No." }, { 0x2120, "SM" }, { 0x2153, "1/3" }, { 0x2154, "2/3" },
    { 0x2160, "I" }, { 0x2161, "II" }, { 0x2162, "III" }, { 0x2163, "IV" }, { 0x2164, "V" }, { 0x2165, "VI" }, { 0x2166, "VII" },
    { 0x2167, "VIII" }, { 0x2168, "IX" }, { 0x2169, "X" }, { 0x2212, "-" }, { 0x2215, "/" }, { 0x2219, "\xB7" }, { 0x22C5, "\xB7" },
    { 0x2605, "*" }, { 0x2606, "*" }, { 0x3000, " " }, { 0x3001, "," }, { 0x3002, "." }, { 0x300C, "\"" }, { 0x300D, "\"" },
    { 0x300E, "\"" }, { 0x300F, "\"" }, { 0x3010, "[" }, { 0x3011, "]" }, { 0x301C, "~" }, { 0x30FB, "\xB7" }, { 0xFF65, "\xB7" },
};

uint32_t Chars_Code(unsigned char c)
{
    return c >= 0x80 && c < 0xA0 ? MARKS[c - 0x80] : c;
}

char Chars_Plain(unsigned char c)
{
    return c >= 0x80 ? PLAIN[c - 0x80] : (char)c;
}

// What's written for a Unicode character: up to 5 characters ending in a 0. known: false if it's just a '?'.
static void FromCode(uint32_t code, char out[6], bool *known)
{
    *known = true;
    out[0] = out[1] = '\0';
    if (code == 0xA0 || (code >= 0x2000 && code <= 0x200A) || code == 0x202F || code == 0x205F)
        out[0] = ' ';                           // spaces of other widths
    else if (code == 0xAD || (code >= 0x0300 && code <= 0x036F) || (code >= 0x200B && code <= 0x200F) ||
             code == 0x2060 || (code >= 0xFE00 && code <= 0xFE0F) || code == 0xFEFF)
        return;                                 // marks over the letter before, and what has no width: left out
    else if (code < 0x80 || (code > 0xA0 && code <= 0xFF))
        out[0] = (char)code;
    else if (code >= 0xFF01 && code <= 0xFF5E)
        out[0] = (char)(code - 0xFF01 + '!');   // ASCII as wide as a Japanese character
    else
    {
        for (int i = 0; i < 32 && code >= 0xA0; i++)
            if (MARKS[i] == code)
                out[0] = (char)(0x80 + i);
        if (out[0] == '\0' && code >= 0x0100 && code <= 0x017F && LATIN[code - 0x0100] != '.')
            out[0] = LATIN[code - 0x0100];
        if (out[0] == '\0' && code >= 0x1E00 && code <= 0x1EFF && LATIN_MORE[code - 0x1E00] != '.')
            out[0] = LATIN_MORE[code - 0x1E00];
        for (size_t i = 0; i < sizeof(OTHERS) / sizeof(OTHERS[0]) && out[0] == '\0'; i++)
            if (OTHERS[i].code == code)
                memcpy(out, OTHERS[i].text, sizeof(OTHERS[i].text));
        if (out[0] == '\0')
        {
            out[0] = '?';
            *known = false;
        }
    }
}

// Adds a character to out (n long so far) if all of it fits. False if it doesn't.
static bool Add(char *out, size_t *n, size_t capacity, uint32_t code, bool *known)
{
    char text[6];
    FromCode(code, text, known);
    size_t length = strlen(text);
    if (*n + length >= capacity)
        return false;
    memcpy(out + *n, text, length);
    *n += length;
    return true;
}

// The character at *p (before end), moving past it. A byte that isn't part of one is taken as Windows-1252.
static uint32_t NextUtf8(const unsigned char **p, const unsigned char *end)
{
    const unsigned char *s = *p;
    uint32_t c = s[0];
    int      more = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
    if (more > 0 && end - s > more)
    {
        uint32_t code = c & (0x3Fu >> more);
        int      i = 1;
        for (; i <= more && (s[i] & 0xC0) == 0x80; i++)
            code = code << 6 | (s[i] & 0x3F);
        if (i > more && code >= (more == 1 ? 0x80u : more == 2 ? 0x800u : 0x10000u))
        {
            *p = s + more + 1;
            return code;
        }
    }
    *p = s + 1;
    return Chars_Code((unsigned char)c);
}

size_t Chars_FromUtf8(char *out, size_t capacity, const char *start, const char *end)
{
    const unsigned char *p = (const unsigned char *)start, *last = (const unsigned char *)end;
    size_t n = 0;
    bool   known;
    while (p < last && Add(out, &n, capacity, NextUtf8(&p, last), &known))
        ;
    out[n] = '\0';
    return n;
}

bool Chars_SmdhTitle(char *out, size_t capacity, const uint8_t *smdh)
{
    // English, French, German, Italian, Spanish, Dutch, Portuguese, Japanese (then the rest can't be read).
    static const uint8_t LANGUAGES[] = { 1, 2, 3, 4, 5, 8, 9, 0 };
    for (size_t l = 0; l < sizeof(LANGUAGES); l++)
    {
        const uint8_t *title = smdh + 8 + LANGUAGES[l] * 0x200;
        size_t n = 0;
        int    shown = 0, unknown = 0;
        for (int i = 0; i < 0x40; i++)
        {
            uint32_t c = (uint32_t)(title[2 * i] | title[2 * i + 1] << 8);
            bool     known;
            if (c == 0)
                break;
            if (c >= 0xDC00 && c <= 0xDFFF)
                continue;                       // the second half of a character past U+FFFF
            if (!Add(out, &n, capacity, c == '\n' ? ' ' : c, &known))
                break;
            if (c > ' ')
                *(known ? &shown : &unknown) += 1;
        }
        out[n] = '\0';
        if (shown > 0 && shown >= unknown)
            return true;
    }
    out[0] = '\0';
    return false;
}

size_t Chars_ToUtf8(char *out, size_t capacity, const char *text)
{
    size_t n = 0;
    for (; *text != '\0'; text++)
    {
        uint32_t code = Chars_Code((unsigned char)*text);
        char     bytes[3];
        size_t   length = 1;
        if (code == 0)
            code = '?';
        if (code < 0x80)
            bytes[0] = (char)code;
        else if (code < 0x800)
        {
            bytes[0] = (char)(0xC0 | code >> 6), bytes[1] = (char)(0x80 | (code & 0x3F));
            length = 2;
        }
        else
        {
            bytes[0] = (char)(0xE0 | code >> 12), bytes[1] = (char)(0x80 | (code >> 6 & 0x3F)), bytes[2] = (char)(0x80 | (code & 0x3F));
            length = 3;
        }
        if (n + length >= capacity)
            break;
        memcpy(out + n, bytes, length);
        n += length;
    }
    out[n] = '\0';
    return n;
}
