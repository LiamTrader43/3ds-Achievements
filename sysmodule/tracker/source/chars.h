#ifndef CHARS_H
#define CHARS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The characters text can have, shared by the app and the tracker. Text is kept one byte a character,
// in Windows-1252: ASCII, then the accented letters and marks of Western Europe's languages (and the
// trademark sign, curly quotes and dashes). So cutting, wrapping and measuring text a byte at a time
// works, also in theme add-ons. It's turned into that where it comes in (a game's SMDH is UTF-16, its
// definitions are UTF-8) and into UTF-8 where it goes out (logs, the share page).
//
// Any other character becomes the plain letter or mark closest to it (a Polish l with a stroke: l), or
// '?' if there isn't one (Japanese).

// The fonts' glyphs (font_inter.h, share_font.h, overlay_theme.h): ' ' to '~', then bytes 128 to 255.
#define CHARS_GLYPHS    (95 + 128)

// Which of them character c is.
static inline int Chars_Glyph(unsigned char c)
{
    return c >= 128 ? 95 + c - 128 : c >= 32 && c <= 126 ? c - 32 : '?' - 32;
}

// Byte c's Unicode character (0: none).
uint32_t Chars_Code(unsigned char c);

// Byte c as a plain ASCII character: e for an e with an accent.
char    Chars_Plain(unsigned char c);

// Copies UTF-8 text [start, end) into out, cut to fit capacity. Bytes that aren't UTF-8 are taken as
// Windows-1252 (a file saved by an old editor). Returns its length.
size_t  Chars_FromUtf8(char *out, size_t capacity, const char *start, const char *end);

// A game's short title from its SMDH (0x36C0 bytes): English, else the first other language's that can be
// read. False, and out empty, if none can: most of each is in characters the fonts don't have.
bool    Chars_SmdhTitle(char *out, size_t capacity, const uint8_t *smdh);

// text in UTF-8, cut to fit capacity (between characters). Returns its length.
size_t  Chars_ToUtf8(char *out, size_t capacity, const char *text);

#endif
