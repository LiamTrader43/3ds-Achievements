#include "menu.h"

// The tracker's own screens list their items' first fields only (OverlayItem: x, y ... radius): the
// fields added for the theme's look stay zero, which is what those items need.
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achievements.h"
#include "heap.h"
#include "hotkey.h"
#include "icons.h"
#include "look.h"
#include "overlay.h"
#include "parts_view.h"
#include "sfx.h"
#include "../../../app/source/trophy.h"

// Luma3DS kernel extension (csvc.s).
Result svcCustomBackdoor(void *func, ...);
Result svcControlProcess(Handle process, u32 op, u32 varg2, u32 varg3);

#define PROCESSOP_SCHEDULE_THREADS  5       // lock (1) / unlock (0) all of a process's threads

// Buttons, active low, through Luma's global physical mapping (as Rosalina's
// menu.h). Only read in kernel mode here.
#define HID_PAD             (*(vu32 *)(0x10146000 | (1u << 31)))

static u32 s_hotkey = HOTKEY_DEFAULT;      // hotkey.h: R + A + Left, or the app's choice (Menu_SetHotkey)
static u32 s_rosalina;                     // Luma's Rosalina menu's combination (Menu_SetRosalina), or 0
#define CLOSE_KEYS          (KEY_B | KEY_SELECT)
#define DIRECTION_KEYS      (KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_L | KEY_R)
#define TICK_NS             (16 * 1000 * 1000LL)
#define REDRAW_MS           100     // also catch a swap the game queued before it was paused

// Layout, the same as the app's bottom screen.
#define WIDTH               320
#define HEIGHT              240
#define MARGIN              8
#define PROGRESS_H          20
#define BOX_H               55
#define BOX_ROWS            ((HEIGHT - PROGRESS_H) / BOX_H)
#define BOX_LEFT            10                      // right of the scrollbar
#define BOX_ICON_X          (BOX_LEFT + 4)
#define BOX_TEXT_X          (BOX_ICON_X + OVERLAY_ICON_SIZE + 8)
#define BOX_TEXT_W          (WIDTH - MARGIN - BOX_TEXT_X)

#define LIST_H              (HEIGHT - PROGRESS_H)   // the boxes' part of the screen
#define SELECT_X            (BOX_LEFT - 2)          // the selected box's outline
#define SELECT_W            (WIDTH - 4 - SELECT_X)
#define SELECT_LINE         2
#define SELECT_RADIUS       8
#define TAP_SLOP            6                       // a touch moving less is a tap

// One achievement in full (A), as the app's.
#define DETAIL_MARGIN       10
#define DETAIL_NAME_LINES   3
#define DETAIL_NAME_LINE    (OVERLAY_LINE_H + 4)
#define DETAIL_LINES        10
#define DETAIL_LINE         (OVERLAY_LINE_H + 3)
#define DETAIL_HINT_Y       (HEIGHT - 16)

#define LINE_CHARS          112     // a line of text, 320 px even in narrow characters
#define MAX_ACHIEVEMENTS    256     // achievements.c's MAX_LINES
#define ICON_PIXELS         (OVERLAY_ICON_SIZE * OVERLAY_ICON_SIZE)
#define ICON_FILE_BYTES     (2 * ICON_PIXELS * 2)   // unlocked, then locked

static const Rgb WHITE = { 255, 255, 255 };
static const Rgb GREEN = { 50, 205, 50 };           // LimeGreen, unlocked
static const Rgb GOLD = { 255, 196, 40 };
static const Rgb GREY = { 140, 140, 150 };
static const Rgb LIGHT = { 205, 205, 212 };         // longer text, easier to read than GREY
static const Rgb HINT = { 255, 209, 102 };
static const Rgb DARK = { 50, 50, 58 };
static const Rgb SCROLLBAR = { 110, 110, 120 };
static const Rgb MISSABLE = { 255, 128, 64 };       // can be missed for good (as in the app)

static const char MISSABLE_TEXT[] = "Missable";
#define DETAIL_PART_LINES   3       // an achievement done in parts: its description gets this many lines
#define MAX_PARTS_SHOWN     24      // on the screen at once (two columns)
#define MAX_PARTS           256     // an achievement's parts (achievements.c's MAX_LINES)

// An achievement's parts in the full view (parts_view.h): all of them, the first line of them shown
// (L/R or Left/Right page through them, the stylus drags them), and what the last full view laid out.
static const char  *s_partNames[MAX_PARTS];
static bool         s_partDone[MAX_PARTS];
static int          s_partsScroll;
static int          s_partsFor = -1;            // the achievement s_partsRows/s_partsLines are for
static int          s_partsRows, s_partsLines, s_partsLineH = 1;

static void PartsForget(void)
{
    s_partsFor = -1;
    s_partsScroll = 0;
}

// rows lines for achievement i's parts (count of them): which show (s_partsScroll, clamped here).
static void PartsLayout(int i, int count, int rows, int lineH, PartsView *v)
{
    PartsView_Make(count, rows, s_partsScroll, v);
    s_partsScroll = v->scroll;
    s_partsFor = i;
    s_partsRows = v->rows;
    s_partsLines = v->lines;
    s_partsLineH = lineH > 0 ? lineH : 1;
}

// The game's own achievement icons (/achievements/<TitleID>/trophy.bin), if it has any.
// Only held while the menu is open.
static u16 *s_gameIcons;
static bool s_hasGameIcons;

// Each achievement's own picture (/achievements/<TitleID>/icons.bin, icons.h), if the game has
// any: where each one's are in the file, which stays open while the menu is, and the last few
// read (a screen shows at most BOX_ROWS + 1, so they're all still here while it's drawn).
#define PICTURE_SLOTS       (BOX_ROWS + 3)
typedef struct
{
    int     achievement;            // -1: empty
    bool    unlocked;
    u32     used;
    u16     pixels[ICON_PIXELS];
} PictureSlot;
static Handle       s_iconsFile;
static IconsPlace  *s_places;       // per achievement in the list; NULL without pictures
static int          s_placeCount;
static PictureSlot *s_pictures;
static u32          s_pictureClock;

// The theme's look while the menu is open (look.h; none: the tracker's own), and the list's
// geometry: the look's or the tracker's own.
static Look         s_look;
static bool         s_hasLook;
static bool         s_lastHadLook;  // the last menu had it (Menu_Stats, after it's freed)
static bool         s_hadSounds;    // and its sounds (Menu_Stats)
static u32          s_freeOpen;     // and the memory left to the system while it was open
typedef struct
{
    int top, pitch, view, rows;     // the first row's top unscrolled, rows apart, the list's height,
                                    // whole rows in it
} Geometry;
static Geometry     s_geo = { PROGRESS_H, BOX_H, LIST_H, BOX_ROWS };

// With a look, pictures are drawn smaller and see-through around them: made into pixels (r g b t,
// column by column) and kept, LOOK_ROW_SLOTS for the rows (a screen shows at most 6) and one for
// the full view, each with the achievement it holds (achievement * 2 + unlocked; -1: none).
#define LOOK_ROW_SLOTS      7
#define LOOK_REDRAW_MS      500     // with a look: redrawn when something changes, else this often
static u8          *s_iconPixels;   // LOOK_ROW_SLOTS row slots of the list's size, then one 48 x 48
static int          s_slotKey[LOOK_ROW_SLOTS + 1];
static u32          s_slotUsed[LOOK_ROW_SLOTS], s_slotClock;

// How long the last menu's screens took to draw (Menu_Stats): in all, the screen itself (the kernel)
// and its flush (overlay.c), reading and shrinking pictures; rows drawn, and draws where nothing changed.
static struct
{
    u32 draws, totalUs, maxUs, screenUs, flushUs, readUs, shrinkUs, rows, unchanged;
} s_drawStats;

static inline u32 MicrosecondsSince(u64 tick)
{
    return (u32)((svcGetSystemTick() - tick) / CPU_TICKS_PER_USEC);
}

// What a picture item holds (OverlayItem.tag): achievement i's, unlocked or not (i -1: the trophy).
static inline u32 PictureTag(int i, bool unlocked)
{
    return (u32)(i * 2 + unlocked + 3);
}

// What can't change while the menu is open (the game is paused), worked out when it opens: asking
// achievements.c goes through the definitions' lines once for each line.
static int  s_unlockedCount, s_listedCount, s_earned, s_pointsTotal;
static u32 *s_measureValues, *s_measureTargets;     // per achievement (NULL: asked each time)
static bool *s_measurePercent;
static int  s_measureCount;

static void CountUp(int count)
{
    Achievements_Progress(&s_unlockedCount, &s_listedCount);
    Achievements_Score(&s_earned, &s_pointsTotal);
    s_measureCount = count;
    s_measureValues = count > 0 ? malloc((size_t)count * (2 * sizeof(u32) + sizeof(bool))) : NULL;
    if (s_measureValues == NULL)
        return;
    s_measureTargets = s_measureValues + count;
    s_measurePercent = (bool *)(s_measureTargets + count);
    Achievements_Measured(s_measureValues, s_measureTargets, s_measurePercent, count);
}

static void FreeCounts(void)
{
    free(s_measureValues);
    s_measureValues = s_measureTargets = NULL;
    s_measurePercent = NULL;
}

// Achievement i's measured progress as text (Achievements_MeasuredTextAt): false if it isn't measured,
// has no value yet or is unlocked.
static bool MeasuredText(int i, bool unlocked, bool full, char *out, size_t size)
{
    if (s_measureValues == NULL)
        return Achievements_MeasuredTextAt(i, full, out, size);
    if (i < 0 || i >= s_measureCount || unlocked || s_measureTargets[i] == 0 || s_measureValues[i] == 0)
        return false;
    Achievements_MeasuredText(s_measureValues[i], s_measureTargets[i], s_measurePercent[i], full, out, size);
    return true;
}

static void ReadButtonsKernel(u32 *out)
{
    *out = ~HID_PAD & 0xFFF;
}

static u32 Buttons(void)
{
    u32 keys = 0;
    svcCustomBackdoor(ReadButtonsKernel, &keys);
    return keys;
}

bool Menu_HotkeyHeld(void)
{
    u32 buttons = Buttons();
    // Rosalina's menu opens on its own buttons: never both. The app doesn't let the two overlap, but Rosalina's can
    // change afterwards. A combination with ZL, ZR, the C-Stick... can't be seen here (only the 12 buttons are).
    if (s_rosalina != 0 && (s_rosalina & ~HOTKEY_BUTTONS) == 0 && (buttons & s_rosalina) == s_rosalina)
        return false;
    return (buttons & s_hotkey) == s_hotkey;
}

void Menu_SetRosalina(u32 combo)
{
    s_rosalina = combo;
}

void Menu_SetHotkey(u32 keys)
{
    s_hotkey = Hotkey_Valid(keys) ? keys : HOTKEY_DEFAULT;
}

bool Menu_GameInFront(u32 *active)
{
    static const char *const names[] = { "APT:A", "APT:U", "APT:S" };
    Handle apt = 0;

    *active = 0;
    srvSetBlockingPolicy(true);     // fail rather than wait when a port is full
    for (u32 i = 0; i < 3 && apt == 0; i++)
        if (R_FAILED(srvGetServiceHandle(&apt, names[i])))
            apt = 0;
    srvSetBlockingPolicy(false);
    if (apt == 0)
        return true;

    // GetAppletManInfo(APTPOS_NONE): [5] is the active applet.
    u32 *cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(0x5, 1, 0);
    cmd[1] = (u32)APTPOS_NONE;
    Result res = svcSendSyncRequest(apt);
    if (R_SUCCEEDED(res))
        res = (Result)cmd[1];
    if (R_SUCCEEDED(res))
        *active = cmd[5];
    svcCloseHandle(apt);

    return R_FAILED(res) || *active == APPID_APPLICATION;
}

// Word-wraps text onto at most maxLines lines of width pixels, the last one ending in
// "..." if it doesn't fit (as the app's DrawWrapped). Returns the number of lines.
static int Wrap(const char *text, int width, char lines[][LINE_CHARS], int maxLines)
{
    int n = 0;

    for (int k = 0; k < maxLines; k++)
        lines[k][0] = '\0';
    for (; n < maxLines && *text != '\0'; n++)
    {
        while (*text == ' ')
            text++;
        int length = (int)strlen(text);
        int fit = Overlay_TextFit(text, width);
        if (fit > LINE_CHARS - 1)
            fit = LINE_CHARS - 1;
        int take = fit;
        if (fit < length)
        {
            while (take > 0 && text[take] != ' ')
                take--;                     // back to the end of a word
            if (take == 0)
                take = fit;                 // one long word
        }
        if (take == 0)
            break;                          // not even one character fits
        if (n == maxLines - 1 && take < length)
            Overlay_Ellipsize(lines[n], LINE_CHARS, text, width);
        else
        {
            memcpy(lines[n], text, take);
            lines[n][take] = '\0';
        }
        text += take;
    }
    return n;
}

// The trophy: the game's own, or the app's.
static const u16 *Trophy(bool unlocked)
{
    return s_hasGameIcons ? (unlocked ? s_gameIcons : s_gameIcons + ICON_PIXELS)
                          : (unlocked ? TROPHY_UNLOCKED : TROPHY_LOCKED);
}

// Achievement i's picture: its own from icons.bin (read now if it isn't one of the last few),
// else the trophy. A locked picture the file leaves out is made from the unlocked one.
static const u16 *Picture(int i, bool unlocked)
{
    if (s_places == NULL || i < 0 || i >= s_placeCount || s_places[i].unlocked == 0)
        return Trophy(unlocked);

    PictureSlot *slot = &s_pictures[0];
    for (int k = 0; k < PICTURE_SLOTS; k++)
    {
        PictureSlot *p = &s_pictures[k];
        if (p->achievement == i && p->unlocked == unlocked)
        {
            p->used = ++s_pictureClock;
            return p->pixels;
        }
        if (p->used < slot->used)
            slot = p;
    }

    u32 offset = unlocked || s_places[i].locked == 0 ? s_places[i].unlocked : s_places[i].locked;
    u32 read = 0;
    u64 start = svcGetSystemTick();
    slot->achievement = -1;
    bool ok = R_SUCCEEDED(FSFILE_Read(s_iconsFile, &read, offset, slot->pixels, ICONS_PICTURE_BYTES)) &&
              read == ICONS_PICTURE_BYTES;
    if (ok && !unlocked && s_places[i].locked == 0)
        Icons_MakeLocked(slot->pixels, slot->pixels);
    s_drawStats.readUs += MicrosecondsSince(start);
    if (!ok)
    {
        s_places[i].unlocked = 0;           // the trophy from now on
        return Trophy(unlocked);
    }
    slot->achievement = i;
    slot->unlocked = unlocked;
    slot->used = ++s_pictureClock;
    return slot->pixels;
}

// Achievement i in full, for names and descriptions too long for its box: its trophy,
// whether it's unlocked and its points, then the whole name and description.
static void DrawDetails(const char **names, const char **descriptions, const u16 *points, const bool *unlocked,
                        const bool *missable, const u8 *partsTotal, int count, int i)
{
    static char         partsHeading[32], partsRange[24], partText[MAX_PARTS_SHOWN][LINE_CHARS], measured[24];
    static char         measuredLine[40], pointsText[12], position[24];
    static char         nameLines[DETAIL_NAME_LINES][LINE_CHARS], lines[DETAIL_LINES][LINE_CHARS];
    static OverlayItem  items[OVERLAY_MAX_ITEMS];
    static const char   upDown[] = "Up/Down: Previous / Next", withParts[] = "L/R: Parts   Up/Down: Previous / Next",
                        withPartsShort[] = "L/R: Parts   Up/Down: Next";
    const char         *other = upDown;
    const int           x = DETAIL_MARGIN, width = WIDTH - 2 * DETAIL_MARGIN, textX = x + OVERLAY_ICON_SIZE + 10;
    bool                got = unlocked[i];
    u32                 n = 0;

    items[n++] = (OverlayItem){ x, DETAIL_MARGIN, 0, 0, WHITE, NULL, Picture(i, got), 0, 0 };
    items[n - 1].tag = PictureTag(i, got);
    items[n++] = (OverlayItem){ textX, DETAIL_MARGIN + 4, 0, 0, got ? GREEN : GREY, got ? "Unlocked" : "Locked", NULL, 0, 0 };
    snprintf(pointsText, sizeof(pointsText), "%u pts", points[i]);
    items[n++] = (OverlayItem){ textX, DETAIL_MARGIN + 22, 0, 0, got ? GOLD : GREY, pointsText, NULL, 0, 0 };
    snprintf(position, sizeof(position), "%d of %d", i + 1, count);
    items[n++] = (OverlayItem){ WIDTH - DETAIL_MARGIN - Overlay_TextWidth(position), DETAIL_MARGIN + 4, 0, 0, GREY, position, NULL, 0, 0 };
    if (missable[i])
        items[n++] = (OverlayItem){ WIDTH - DETAIL_MARGIN - Overlay_TextWidth(MISSABLE_TEXT), DETAIL_MARGIN + 22, 0, 0,
                                    got ? GREY : MISSABLE, MISSABLE_TEXT, NULL, 0, 0 };

    int y = DETAIL_MARGIN + OVERLAY_ICON_SIZE + 10;
    int nameCount = Wrap(names[i], width, nameLines, DETAIL_NAME_LINES);
    for (int k = 0; k < nameCount; k++, y += DETAIL_NAME_LINE)
        items[n++] = (OverlayItem){ x, y, 0, 0, got ? GREEN : WHITE, nameLines[k], NULL, 0, 0 };

    y += 4;
    int room = (DETAIL_HINT_Y - 4 - y) / DETAIL_LINE;
    if (room > DETAIL_LINES)
        room = DETAIL_LINES;
    if (partsTotal[i] > 0 && room > DETAIL_PART_LINES)
        room = DETAIL_PART_LINES;           // leave the rest for its parts
    bool progressShown = partsTotal[i] == 0 && MeasuredText(i, unlocked[i], true, measured, sizeof(measured));
    if (progressShown && room > 1)
        room--;                             // a line for its progress
    int lineCount = Wrap(descriptions[i][0] != '\0' ? descriptions[i] : "No description.", width, lines, room > 0 ? room : 1);
    for (int k = 0; k < lineCount; k++, y += DETAIL_LINE)
        items[n++] = (OverlayItem){ x, y, 0, 0, LIGHT, lines[k], NULL, 0, 0 };

    // Measured progress (a number the game keeps, e.g. coins collected).
    if (progressShown)
    {
        snprintf(measuredLine, sizeof(measuredLine), "Progress: %s", measured);
        items[n++] = (OverlayItem){ x, y + 6, 0, 0, WHITE, measuredLine, NULL, 0, 0 };
    }

    // Done in parts: how many, then each part, green when done (two columns when needed, left to
    // right; more than fit scroll, with which ones show at the right of the heading).
    int parts = partsTotal[i] > 0 ? Achievements_PartList(i, s_partNames, s_partDone, MAX_PARTS) : 0;
    if (parts > 0)
    {
        int done = 0;
        for (int k = 0; k < parts; k++)
            done += s_partDone[k];
        y += 6;
        snprintf(partsHeading, sizeof(partsHeading), "Parts: %d of %d done", done, parts);
        items[n++] = (OverlayItem){ x, y, 0, 0, WHITE, partsHeading, NULL, 0, 0 };
        int headingY = y;
        y += DETAIL_LINE + 2;
        int rows = (DETAIL_HINT_Y - 4 - y) / DETAIL_LINE;
        int itemsLeft = (int)OVERLAY_MAX_ITEMS - (int)n - 3;    // the hints take 2, which ones show 1
        rows = rows * 2 > itemsLeft ? itemsLeft / 2 : rows;
        rows = rows * 2 > MAX_PARTS_SHOWN ? MAX_PARTS_SHOWN / 2 : rows;
        PartsView v;
        PartsLayout(i, parts, rows, DETAIL_LINE, &v);
        if (v.lines > v.rows)
        {
            snprintf(partsRange, sizeof(partsRange), "%d-%d of %d", v.first + 1, v.first + v.count, parts);
            items[n++] = (OverlayItem){ x + width - Overlay_TextWidth(partsRange), headingY, 0, 0, GREY, partsRange, NULL, 0, 0 };
            int room = WIDTH - 2 * DETAIL_MARGIN - Overlay_TextWidth("B: Back") - 12;
            other = Overlay_TextWidth(withParts) <= room ? withParts : withPartsShort;
        }
        int columnW = width / v.columns;
        for (int k = 0; k < v.count; k++)
        {
            int part = v.first + k;
            Overlay_Ellipsize(partText[k], LINE_CHARS, s_partNames[part], columnW - 8);
            items[n++] = (OverlayItem){ x + (k % v.columns) * columnW, y + (k / v.columns) * DETAIL_LINE, 0, 0,
                                        s_partDone[part] ? GREEN : GREY, partText[k], NULL, 0, 0 };
        }
    }

    items[n++] = (OverlayItem){ x, DETAIL_HINT_Y, 0, 0, HINT, "B: Back", NULL, 0, 0 };
    items[n++] = (OverlayItem){ WIDTH - DETAIL_MARGIN - Overlay_TextWidth(other), DETAIL_HINT_Y, 0, 0, HINT, other, NULL, 0, 0 };
    Overlay_DrawScreen(items, n);
}

// Instead of the list when the game's achievements aren't loaded (main.c: a plugin its
// definitions block runs in it, or it isn't a version they're for): why, then what to do.
static void DrawBlocked(const char *why, const char *advice)
{
    static char         lines[3][LINE_CHARS], adviceLines[2][LINE_CHARS];
    static OverlayItem  items[OVERLAY_MAX_ITEMS];
    static const char   title[] = "Achievements aren't loaded";
    const int           width = WIDTH - 2 * DETAIL_MARGIN;
    u32                 n = 0;
    int                 y = 52;

    items[n++] = (OverlayItem){ (WIDTH - OVERLAY_ICON_SIZE) / 2, y, 0, 0, WHITE, NULL, Trophy(false), 0, 0 };
    y += OVERLAY_ICON_SIZE + 14;
    items[n++] = (OverlayItem){ (WIDTH - Overlay_TextWidth(title)) / 2, y, 0, 0, GOLD, title, NULL, 0, 0 };
    y += DETAIL_NAME_LINE + 6;
    int count = Wrap(why, width, lines, 3);
    for (int k = 0; k < count; k++, y += DETAIL_LINE)
        items[n++] = (OverlayItem){ (WIDTH - Overlay_TextWidth(lines[k])) / 2, y, 0, 0, LIGHT, lines[k], NULL, 0, 0 };
    y += 6;
    count = advice != NULL ? Wrap(advice, width, adviceLines, 2) : 0;
    for (int k = 0; k < count; k++, y += DETAIL_LINE)
        items[n++] = (OverlayItem){ (WIDTH - Overlay_TextWidth(adviceLines[k])) / 2, y, 0, 0, LIGHT, adviceLines[k],
                                    NULL, 0, 0 };
    items[n++] = (OverlayItem){ DETAIL_MARGIN, DETAIL_HINT_Y, 0, 0, HINT, "B: Close", NULL, 0, 0 };
    Overlay_DrawScreen(items, n);
}

// ---- The theme's look (s_look): its screens with the list drawn into them, laid out as its layout says

static inline Rgb C(OvColor c)
{
    return (Rgb){ c.r, c.g, c.b };
}

// format with %1 and %2 replaced by a and b.
static void Format(char *out, size_t size, const char *format, int a, int b)
{
    size_t n = 0;
    for (const char *f = format; *f != '\0' && n + 1 < size; f++)
    {
        if (f[0] == '%' && (f[1] == '1' || f[1] == '2'))
        {
            n += (size_t)snprintf(out + n, size - n, "%d", f[1] == '1' ? a : b);
            if (n >= size)
                n = size - 1;
            f++;
        }
        else
            out[n++] = *f;
    }
    out[n] = '\0';
}

// Where the 16 points of each pixel of a picture made `size` pixels wide fall in the 48x48 one, as SMDH
// offsets: a column's part (xPart) plus a row's part (yPart), for each of the size * 4 points along a side.
static int s_scaleSize;
static u16 s_xPart[OVERLAY_ICON_SIZE * 4], s_yPart[OVERLAY_ICON_SIZE * 4];

static void ScaleTables(int size)
{
    if (s_scaleSize == size)
        return;
    for (int k = 0; k < size * 4; k++)
    {
        int s = (k * 2 + 1) * OVERLAY_ICON_SIZE / (size * 8);       // the 48 px coordinate under point k
        s_xPart[k] = (u16)((s / 8) * 64 + ((s & 1) | ((s & 2) << 1) | ((s & 4) << 2)));
        s_yPart[k] = (u16)((s / 8) * 6 * 64 + (((s & 1) << 1) | ((s & 2) << 2) | ((s & 4) << 3)));
    }
    s_scaleSize = size;
}

// A 48x48 trophy picture (SMDH tiles, black around it see-through) made size x size pixels into
// out (r g b t, column by column): each pixel the average of 16 points of the picture under it, 4
// across by 4 down. A row of the picture's points across is added up once for every pixel column
// (a few rows of pixels share a row of the picture), then each pixel adds up its 4 rows.
static void ScalePicture(const u16 *icon, int size, u8 *out)
{
    enum { ROWS_KEPT = 4 };
    u32 rb[OVERLAY_ICON_SIZE], gs[OVERLAY_ICON_SIZE];   // per pixel column: r | b << 16, g | points << 16
    u32 rowRb[ROWS_KEPT][OVERLAY_ICON_SIZE], rowGs[ROWS_KEPT][OVERLAY_ICON_SIZE];
    int rowOf[ROWS_KEPT] = { -1, -1, -1, -1 }, next = 0;

    ScaleTables(size);
    for (int dy = 0; dy < size; dy++)
    {
        memset(rb, 0, sizeof(rb));
        memset(gs, 0, sizeof(gs));
        for (int i = 0; i < 4; i++)
        {
            int y = s_yPart[dy * 4 + i], slot = -1;
            for (int k = 0; k < ROWS_KEPT; k++)
                if (rowOf[k] == y)
                    slot = k;
            if (slot < 0)
            {
                slot = next;
                next = (next + 1) % ROWS_KEPT;
                rowOf[slot] = y;
                for (int dx = 0; dx < size; dx++)
                {
                    const u16 *xs = &s_xPart[dx * 4];
                    u32        sumRb = 0, sumGs = 0;
                    for (int j = 0; j < 4; j++)
                    {
                        u32 v = icon[xs[j] + y];
                        if (v != 0)         // not the black around the trophy
                            sumRb += (((v >> 11) & 31) << 3) | ((v & 31) << 3) << 16,
                            sumGs += (((v >> 5) & 63) << 2) | 1u << 16;
                    }
                    rowRb[slot][dx] = sumRb, rowGs[slot][dx] = sumGs;
                }
            }
            for (int dx = 0; dx < size; dx++)
                rb[dx] += rowRb[slot][dx], gs[dx] += rowGs[slot][dx];
        }
        for (int dx = 0; dx < size; dx++)
        {
            u8 *px = out + ((u32)dx * size + dy) * 4;
            px[0] = (u8)((rb[dx] & 0xFFFF) >> 4), px[1] = (u8)((gs[dx] & 0xFFFF) >> 4), px[2] = (u8)(rb[dx] >> 20);
            px[3] = (u8)(255 - (gs[dx] >> 16) * 255 / 16);
        }
    }
}

// Achievement i's picture made `size` pixels, kept: a row slot (the one used longest ago if it isn't
// there), or (full) the full view's.
static const u8 *LookPicture(int i, bool unlocked, int size, bool full)
{
    const int rowBytes = s_look.layout->list.iconSize * s_look.layout->list.iconSize * 4;
    int key = i * 2 + unlocked, slot = full ? LOOK_ROW_SLOTS : -1;
    for (int k = 0; k < LOOK_ROW_SLOTS && slot < 0; k++)
        if (s_slotKey[k] == key)
            slot = k;
    if (slot < 0)
    {
        slot = 0;
        for (int k = 1; k < LOOK_ROW_SLOTS; k++)
            if (s_slotUsed[k] < s_slotUsed[slot])
                slot = k;
    }
    if (slot < LOOK_ROW_SLOTS)
        s_slotUsed[slot] = ++s_slotClock;
    u8 *pixels = s_iconPixels + slot * rowBytes;
    if (s_slotKey[slot] != key)
    {
        const u16 *picture = i < 0 ? Trophy(false) : Picture(i, unlocked);
        u64        start = svcGetSystemTick();
        ScalePicture(picture, size, pixels);
        s_drawStats.shrinkUs += MicrosecondsSince(start);
        s_slotKey[slot] = key;
    }
    return pixels;
}

// The look's picture image, or NULL if it has none.
static const OvImage *LookImage(int image)
{
    return OvPack_Has(&s_look.pack, image) ? &s_look.pack.images[image] : NULL;
}

typedef struct
{
    OverlayItem    *items;
    u32             n;
    s16             clipTop, clipBottom;    // for what's added now
} Screen;

static void Add(Screen *s, OverlayItem it)
{
    if (s->n >= OVERLAY_MAX_ITEMS)
        return;
    it.clipTop = s->clipTop, it.clipBottom = s->clipBottom;
    s->items[s->n++] = it;
}

static void AddText(Screen *s, int x, int y, int font, OvColor color, const char *text)
{
    Add(s, (OverlayItem){ .x = (s16)x, .y = (s16)y, .color = C(color), .text = text, .font = (u8)font });
}

static void AddImage(Screen *s, int image, int x, int y)
{
    const OvImage *img = LookImage(image);
    if (img != NULL)
        Add(s, (OverlayItem){ .x = (s16)x, .y = (s16)y, .image = img });
}

// Achievement i's picture (LookPicture), size pixels.
static void AddPicture(Screen *s, int x, int y, int size, int i, bool unlocked, bool full)
{
    Add(s, (OverlayItem){ .x = (s16)x, .y = (s16)y, .width = (u16)size, .height = (u16)size,
                          .pixels = LookPicture(i, unlocked, size, full), .tag = PictureTag(i, unlocked) });
}

// A badge with label text, its left edge at x (right: its right edge at x), its top at y. Returns its
// other edge.
static int AddBadge(Screen *s, int style, const char *text, int x, int y, bool right)
{
    const OvBadge *b = &s_look.layout->badges[style];
    int w = b->padLeft + Overlay_TextWidth(text) + b->padRight, left = right ? x - w : x;
    const OvImage *img = LookImage(OV_IMAGE_BADGE + style);
    if (img != NULL)
        Add(s, (OverlayItem){ .x = (s16)left, .y = (s16)y, .width = (u16)(img->w + w - b->drawnW), .image = img,
                              .capLeft = b->capLeft, .capRight = b->capRight });
    AddText(s, left + b->padLeft, y + b->textDy, OV_FONT_SMALL, b->text, text);
    return right ? left : left + w;
}

// A screen's texts with their numbers (texts[k].show): a, b for each kind.
typedef struct
{
    int     unlocked, total, earned, points, position, count;
} Numbers;

// Lays out and adds a screen's texts (a text joined to the next is one line with it); where each one
// went in lefts and rights (for the progress bar).
static void AddTexts(Screen *s, const OvText *texts, const Numbers *num, char out[4][40], int *lefts, int *rights)
{
    for (int k = 0; k < 4; k++)
    {
        lefts[k] = rights[k] = 0;
        out[k][0] = '\0';
    }
    for (int k = 0; k < 4; k++)
    {
        const OvText *t = &texts[k];
        if (t->show == OV_SHOW_NONE || (t->show == OV_SHOW_POSITION && num->count == 0))
            continue;
        int a = t->show == OV_SHOW_UNLOCKED ? num->unlocked : t->show == OV_SHOW_POINTS ? num->earned : num->position;
        int b = t->show == OV_SHOW_UNLOCKED ? num->total : t->show == OV_SHOW_POINTS ? num->points : num->count;
        bool complete = num->total > 0 && num->unlocked == num->total;
        Format(out[k], sizeof(out[k]), t->format, a, b);
        int w = Overlay_TextWidthIn(t->font, out[k]), w2 = 0;
        const OvText *next = t->joinNext && k < 3 ? &texts[k + 1] : NULL;
        if (next != NULL)
        {
            int a2 = next->show == OV_SHOW_UNLOCKED ? num->unlocked : next->show == OV_SHOW_POINTS ? num->earned : num->position;
            int b2 = next->show == OV_SHOW_UNLOCKED ? num->total : next->show == OV_SHOW_POINTS ? num->points : num->count;
            Format(out[k + 1], sizeof(out[k + 1]), next->format, a2, b2);
            w2 = Overlay_TextWidthIn(next->font, out[k + 1]);
        }
        int x = t->align == OV_RIGHT ? t->x - (w + w2) : t->align == OV_CENTRE ? t->x - (w + w2) / 2 : t->x;
        AddText(s, x, t->y, t->font, complete ? t->complete : t->color, out[k]);
        lefts[k] = x, rights[k] = x + w;
        if (next != NULL)
        {
            AddText(s, x + w, t->y + t->joinDy, next->font, complete ? next->complete : next->color, out[k + 1]);
            lefts[k + 1] = x + w, rights[k + 1] = x + w + w2;
            k++;
        }
    }
}

static void AddRect(Screen *s, int x, int y, int w, int h, int radius, OvColor color)
{
    if (w > 0 && h > 0)
        Add(s, (OverlayItem){ .x = (s16)x, .y = (s16)y, .width = (u16)w, .height = (u16)h, .color = C(color),
                              .radius = (u8)(radius < h / 2 ? radius : h / 2) });
}

static Numbers ListNumbers(int count, int selected)
{
    Numbers num = { s_unlockedCount, s_listedCount, s_earned, s_pointsTotal, 0, 0 };
    num.position = selected + 1;
    num.count = count;
    return num;
}

// The look's list: its screen, a row per achievement scrolled by scroll pixels, its texts, progress
// bar and scrollbar.
static void DrawLook(const char **names, const char **descriptions, const u16 *points, const bool *unlocked,
                     const bool *missable, const u8 *partsDone, const u8 *partsTotal, int count, int scroll, int selected)
{
    enum { ROWS = LOOK_ROW_SLOTS };
    static OverlayItem  items[OVERLAY_MAX_ITEMS];
    static char         boxPoints[ROWS][12], boxParts[ROWS][24], boxName[ROWS][LINE_CHARS], boxLines[ROWS][4][LINE_CHARS];
    static char         texts[4][40];
    const OvList       *li = &s_look.layout->list;
    Screen              s = { items, 0, 0, 0 };
    int                 lefts[4], rights[4];

    AddImage(&s, OV_IMAGE_LIST, 0, 0);
    if (count == 0)
    {
        static const char empty[] = "No achievements for this game.";
        int w = Overlay_TextWidth(empty);
        AddText(&s, li->emptyAlign == OV_CENTRE ? li->emptyX - w / 2 : li->emptyAlign == OV_RIGHT ? li->emptyX - w : li->emptyX,
                li->emptyY, OV_FONT_SMALL, li->empty, empty);
    }

    // The rows, inside the list's part of the screen: picture | name, badges from the right (points,
    // parts or progress while locked, "Missable" while locked) | description.
    s.clipTop = li->clipTop, s.clipBottom = li->clipBottom;
    int first = scroll / li->pitch, top = li->top - scroll % li->pitch;
    for (int row = 0; row < ROWS - 1 && first + row < count && top + row * li->pitch < li->clipBottom; row++)
    {
        int  i = first + row, y = top + row * li->pitch;
        bool got = unlocked[i];

        AddImage(&s, i == selected ? OV_IMAGE_ROW_SELECTED : OV_IMAGE_ROW, 0, y);
        AddPicture(&s, li->iconX, y + li->iconY, li->iconSize, i, got, false);

        Format(boxPoints[row], sizeof(boxPoints[row]), li->pointsFormat, points[i], 0);
        int x = AddBadge(&s, got ? OV_BADGE_POINTS : OV_BADGE_POINTS_LOCKED, boxPoints[row], li->badgeRight, y + li->badgeY, true);
        bool progress = false;
        if (!got && partsTotal[i] > 0)
        {
            snprintf(boxParts[row], sizeof(boxParts[row]), "%u/%u", partsDone[i], partsTotal[i]);
            progress = true;
        }
        else if (!got)
            progress = MeasuredText(i, got, false, boxParts[row], sizeof(boxParts[row]));
        if (progress)
            x = AddBadge(&s, OV_BADGE_PROGRESS, boxParts[row], x - li->badgeGap, y + li->badgeY, true);
        if (!got && missable[i])
            x = AddBadge(&s, OV_BADGE_MISSABLE, MISSABLE_TEXT, x - li->badgeGap, y + li->badgeY, true);

        Overlay_Ellipsize(boxName[row], LINE_CHARS, names[i], x - li->nameGap - li->nameX);
        AddText(&s, li->nameX, y + li->nameY, OV_FONT_SMALL, got ? li->nameOn : li->nameOff, boxName[row]);
        const char *description = descriptions[i][0] != '\0' ? descriptions[i] : "No description.";
        int lines = 1;
        if (li->descLines == 1)
            Overlay_Ellipsize(boxLines[row][0], LINE_CHARS, description, li->descWidth);
        else
            lines = Wrap(description, li->descWidth, boxLines[row], li->descLines);
        for (int k = 0; k < lines; k++)
            AddText(&s, li->descX, y + li->descY + k * li->descLineH, OV_FONT_SMALL, got ? li->descOn : li->descOff,
                    boxLines[row][k]);
    }
    s.clipTop = s.clipBottom = 0;

    // The texts, and the progress bar between two of them.
    Numbers num = ListNumbers(count, selected);
    AddTexts(&s, li->texts, &num, texts, lefts, rights);
    const OvBar *bar = &li->bar;
    if (bar->h > 0)
    {
        int left = rights[bar->leftText] + bar->gap, right = lefts[bar->rightText] - bar->gap;
        AddRect(&s, left, bar->y, right - left, bar->h, bar->radius, bar->track);
        if (num.total > 0 && num.unlocked > 0 && right > left)
        {
            int fill = (right - left) * num.unlocked / num.total;
            AddRect(&s, left, bar->y, fill < bar->h ? bar->h : fill, bar->h, bar->radius,
                    num.unlocked == num.total ? bar->full : bar->fill);
        }
    }

    // The scrollbar: the thumb as long as the share of the list shown.
    const OvScroll *sb = &li->scroll;
    int content = count * li->pitch;
    if (sb->w > 0 && count > 0 && content > li->view)
    {
        int thumb = sb->h * li->view / content;
        thumb = thumb < sb->minThumb ? sb->minThumb : thumb;
        AddRect(&s, sb->x, sb->y, sb->w, sb->h, sb->radius, sb->track);
        AddRect(&s, sb->x, sb->y + (sb->h - thumb) * scroll / (content - li->view), sb->w, thumb, sb->radius, sb->thumb);
    }
    else if (sb->w > 0 && count > 0 && sb->always)
        AddRect(&s, sb->x, sb->y, sb->w, sb->h, sb->radius, sb->thumb);

    Overlay_DrawScreen(items, s.n);
}

// The look's full view of achievement i.
static void DrawLookDetails(const char **names, const char **descriptions, const u16 *points, const bool *unlocked,
                            const bool *missable, const u8 *partsTotal, int count, int i)
{
    static OverlayItem  items[OVERLAY_MAX_ITEMS];
    static char         partsHeading[32], partsRange[24], partText[MAX_PARTS_SHOWN][LINE_CHARS], measured[24];
    static char         measuredLine[40];
    static char         pointsText[16], texts[4][40];
    static char         nameLines[6][LINE_CHARS], lines[DETAIL_LINES][LINE_CHARS];
    const OvDetails    *d = &s_look.layout->details;
    Screen              s = { items, 0, 0, 0 };
    bool                got = unlocked[i];
    int                 lefts[4], rights[4];

    AddImage(&s, OV_IMAGE_DETAILS, 0, 0);
    AddPicture(&s, d->iconX, d->iconY, OVERLAY_ICON_SIZE, i, got, true);

    int after = AddBadge(&s, got ? OV_BADGE_UNLOCKED : OV_BADGE_LOCKED, got ? "Unlocked" : "Locked", d->statusX, d->statusY, false);
    if (missable[i])
    {
        int style = got ? OV_BADGE_MISSABLE_DONE : OV_BADGE_MISSABLE;
        if (d->missableRight > 0)
            AddBadge(&s, style, MISSABLE_TEXT, d->missableRight, d->missableY, true);
        else
            AddBadge(&s, style, MISSABLE_TEXT, after + d->badgeGap, d->missableY, false);
    }
    Format(pointsText, sizeof(pointsText), d->pointsFormat, points[i], 0);
    AddText(&s, d->pointsX, d->pointsY, OV_FONT_SMALL, got ? d->pointsOn : d->pointsOff, pointsText);
    Numbers num = ListNumbers(count, i);
    AddTexts(&s, d->texts, &num, texts, lefts, rights);

    int y = d->nameY;
    int nameCount = Wrap(names[i], d->nameWidth, nameLines, d->nameLines);
    for (int k = 0; k < nameCount; k++, y += d->nameLineH)
        AddText(&s, d->nameX, y, OV_FONT_SMALL, got ? d->nameOn : d->nameOff, nameLines[k]);

    y += d->descGap;
    int room = (d->bottom - y) / d->descLineH;
    room = room > DETAIL_LINES ? DETAIL_LINES : room;
    if (partsTotal[i] > 0 && room > d->partLines)
        room = d->partLines;                // leave the rest for its parts
    bool progressShown = partsTotal[i] == 0 && MeasuredText(i, got, true, measured, sizeof(measured));
    if (progressShown && d->measuredRight == 0 && room > 1)
        room--;                             // a line for its progress
    int lineCount = Wrap(descriptions[i][0] != '\0' ? descriptions[i] : "No description.", d->nameWidth, lines,
                         room > 0 ? room : 1);
    for (int k = 0; k < lineCount; k++, y += d->descLineH)
        AddText(&s, d->nameX, y, OV_FONT_SMALL, d->desc, lines[k]);

    if (progressShown)
    {
        snprintf(measuredLine, sizeof(measuredLine), "Progress: %s", measured);
        if (d->measuredRight > 0)
            AddText(&s, d->measuredRight - Overlay_TextWidth(measuredLine), d->measuredY, OV_FONT_SMALL, d->measured, measuredLine);
        else
            AddText(&s, d->nameX, y + 6, OV_FONT_SMALL, d->measured, measuredLine);
    }

    // Done in parts: how many, then each part, done ones in their colour (two columns when needed, left
    // to right; more than fit scroll, with which ones show at the right of the heading).
    int parts = partsTotal[i] > 0 ? Achievements_PartList(i, s_partNames, s_partDone, MAX_PARTS) : 0;
    if (parts > 0)
    {
        int done = 0;
        for (int k = 0; k < parts; k++)
            done += s_partDone[k];
        y += d->partsGap;
        snprintf(partsHeading, sizeof(partsHeading), "Parts: %d of %d done", done, parts);
        AddText(&s, d->nameX, y, OV_FONT_SMALL, d->partsHeading, partsHeading);
        int headingY = y;
        y += d->descLineH + 2;
        int rows = (d->bottom - y) / d->descLineH;
        int itemsLeft = (int)OVERLAY_MAX_ITEMS - (int)s.n - 1;      // which ones show takes 1
        rows = rows * 2 > itemsLeft ? itemsLeft / 2 : rows;
        rows = rows * 2 > MAX_PARTS_SHOWN ? MAX_PARTS_SHOWN / 2 : rows;
        if (rows > 0)
        {
            PartsView v;
            PartsLayout(i, parts, rows, d->descLineH, &v);
            if (v.lines > v.rows)
            {
                snprintf(partsRange, sizeof(partsRange), "%d-%d of %d", v.first + 1, v.first + v.count, parts);
                AddText(&s, d->nameX + d->nameWidth - Overlay_TextWidth(partsRange), headingY, OV_FONT_SMALL,
                        d->partOpen, partsRange);
            }
            int columnW = d->nameWidth / v.columns;
            for (int k = 0; k < v.count; k++)
            {
                int part = v.first + k;
                Overlay_Ellipsize(partText[k], LINE_CHARS, s_partNames[part], columnW - 8);
                AddText(&s, d->nameX + (k % v.columns) * columnW, y + (k / v.columns) * d->descLineH, OV_FONT_SMALL,
                        s_partDone[part] ? d->partDone : d->partOpen, partText[k]);
            }
        }
    }
    Overlay_DrawScreen(items, s.n);
}

// The look's "not loaded" screen: why, then what to do, centred.
static void DrawLookBlocked(const char *why, const char *advice)
{
    static OverlayItem  items[OVERLAY_MAX_ITEMS];
    static char         lines[3][LINE_CHARS], adviceLines[2][LINE_CHARS];
    static const char   title[] = "Achievements aren't loaded";
    const OvBlocked    *b = &s_look.layout->blocked;
    Screen              s = { items, 0, 0, 0 };

    AddImage(&s, OV_IMAGE_BLOCKED, 0, 0);
    if (b->iconY >= 0)
        AddPicture(&s, (WIDTH - OVERLAY_ICON_SIZE) / 2, b->iconY, OVERLAY_ICON_SIZE, -1, false, true);
    AddText(&s, (WIDTH - Overlay_TextWidth(title)) / 2, b->titleY, OV_FONT_SMALL, b->title, title);
    int y = b->textY;
    int count = Wrap(why, b->width, lines, 3);
    for (int k = 0; k < count; k++, y += b->lineH)
        AddText(&s, (WIDTH - Overlay_TextWidth(lines[k])) / 2, y, OV_FONT_SMALL, b->text, lines[k]);
    y += b->gap;
    count = advice != NULL ? Wrap(advice, b->width, adviceLines, 2) : 0;
    for (int k = 0; k < count; k++, y += b->lineH)
        AddText(&s, (WIDTH - Overlay_TextWidth(adviceLines[k])) / 2, y, OV_FONT_SMALL, b->text, adviceLines[k]);
    Overlay_DrawScreen(items, s.n);
}

// Reads the theme's look for the menu (none: the tracker's own), its pictures' room, and the list's
// geometry.
static void LoadLook(void)
{
    const char *why;
    s_hasLook = Look_Load(&s_look, true, &why);
    if (s_hasLook)
    {
        int iconSize = s_look.layout->list.iconSize;
        s_iconPixels = malloc((size_t)(LOOK_ROW_SLOTS * iconSize * iconSize + OVERLAY_ICON_SIZE * OVERLAY_ICON_SIZE) * 4);
        if (s_iconPixels == NULL)
        {
            Look_Free(&s_look);
            s_hasLook = false;
        }
    }
    if (s_hasLook)
    {
        const OvList *li = &s_look.layout->list;
        s_geo = (Geometry){ li->top, li->pitch, li->view, li->view / li->pitch };
        Overlay_SetLook(&s_look.pack, s_look.layout);
        for (int k = 0; k <= LOOK_ROW_SLOTS; k++)
            s_slotKey[k] = -1;              // no pictures made yet
        memset(s_slotUsed, 0, sizeof(s_slotUsed));
        s_slotClock = 0;
    }
    else
        s_geo = (Geometry){ PROGRESS_H, BOX_H, LIST_H, BOX_ROWS };
    s_lastHadLook = s_hasLook;
}

static void FreeLook(void)
{
    Overlay_SetLook(NULL, NULL);
    Look_Free(&s_look);
    free(s_iconPixels);
    s_iconPixels = NULL;
    s_hasLook = false;
}

// scroll is in pixels, so a drag can stop between two boxes. The selected box has a
// white outline.
static void Draw(const char **names, const char **descriptions, const u16 *points, const bool *unlocked,
                 const bool *missable, const u8 *partsDone, const u8 *partsTotal, int count, int scroll, int selected)
{
    enum { ROWS = BOX_ROWS + 1 };           // a partly scrolled list shows one more
    static const Rgb    BLACK = { 0, 0, 0 };
    static char         progress[24], score[24], boxParts[ROWS][24];
    static char         boxPoints[ROWS][12], boxName[ROWS][LINE_CHARS], boxLines[ROWS][2][LINE_CHARS];
    static OverlayItem  items[OVERLAY_MAX_ITEMS];
    u32                 n = 0;
    int                 done, total, earned, available;

    if (count == 0)
        items[n++] = (OverlayItem){ MARGIN, PROGRESS_H + 8, 0, 0, WHITE, "No achievements for this game.", NULL, 0, 0 };

    // One box per achievement: icon | name, "Missable" while it's locked and can be missed,
    // "3/6" while it's locked and done in parts, points / description.
    int first = scroll / BOX_H;
    int top = PROGRESS_H - scroll % BOX_H;
    for (int row = 0; row < ROWS && first + row < count && top + row * BOX_H < HEIGHT; row++)
    {
        int  i = first + row, y = top + row * BOX_H;
        bool got = unlocked[i];

        snprintf(boxPoints[row], sizeof(boxPoints[row]), "%u pts", points[i]);
        int pointsX = WIDTH - MARGIN - Overlay_TextWidth(boxPoints[row]);
        int nameEnd = pointsX;
        bool warn = missable[i] && !got, parts = partsTotal[i] > 0 && !got;
        int  partsX = 0;
        if (parts)
            snprintf(boxParts[row], sizeof(boxParts[row]), "%u/%u", partsDone[i], partsTotal[i]);
        else            // measured progress ("4,200/5,000") goes where parts would
            parts = MeasuredText(i, got, false, boxParts[row], sizeof(boxParts[row]));
        if (parts)
        {
            nameEnd -= Overlay_TextWidth(boxParts[row]) + 8;
            partsX = nameEnd;
        }
        if (warn)
            nameEnd -= Overlay_TextWidth(MISSABLE_TEXT) + 8;
        Overlay_Ellipsize(boxName[row], LINE_CHARS, names[i], nameEnd - 6 - BOX_TEXT_X);
        Wrap(descriptions[i][0] != '\0' ? descriptions[i] : "No description.", BOX_TEXT_W, boxLines[row], 2);

        if (i == selected)
            items[n++] = (OverlayItem){ SELECT_X, y, SELECT_W, BOX_H, WHITE, NULL, NULL, SELECT_LINE, SELECT_RADIUS };
        items[n++] = (OverlayItem){ BOX_ICON_X, y + (BOX_H - OVERLAY_ICON_SIZE) / 2, 0, 0, WHITE, NULL, Picture(i, got), 0, 0 };
        items[n - 1].tag = PictureTag(i, got);
        items[n++] = (OverlayItem){ BOX_TEXT_X, y + 6, 0, 0, got ? GREEN : WHITE, boxName[row], NULL, 0, 0 };
        items[n++] = (OverlayItem){ pointsX, y + 6, 0, 0, got ? GOLD : GREY, boxPoints[row], NULL, 0, 0 };
        if (warn)
            items[n++] = (OverlayItem){ nameEnd, y + 6, 0, 0, MISSABLE, MISSABLE_TEXT, NULL, 0, 0 };
        if (parts)
            items[n++] = (OverlayItem){ partsX, y + 6, 0, 0, GOLD, boxParts[row], NULL, 0, 0 };
        items[n++] = (OverlayItem){ BOX_TEXT_X, y + 24, 0, 0, GREY, boxLines[row][0], NULL, 0, 0 };
        items[n++] = (OverlayItem){ BOX_TEXT_X, y + 24 + OVERLAY_LINE_H + 2, 0, 0, GREY, boxLines[row][1], NULL, 0, 0 };
    }

    // The header goes on last, so a box scrolling off the top slides under it. Unlocks
    // on the left, score on the right, the progress bar between them.
    items[n++] = (OverlayItem){ 0, 0, WIDTH, PROGRESS_H, BLACK, NULL, NULL, 0, 0 };
    done = s_unlockedCount, total = s_listedCount, earned = s_earned, available = s_pointsTotal;
    snprintf(progress, sizeof(progress), "%d/%d unlocked", done, total);
    snprintf(score, sizeof(score), "%d/%d pts", earned, available);
    int left = MARGIN + Overlay_TextWidth(progress) + 8;
    int right = WIDTH - MARGIN - Overlay_TextWidth(score);
    int bar = right - 8 - left;

    items[n++] = (OverlayItem){ MARGIN, 5, 0, 0, done == total && total > 0 ? GREEN : WHITE, progress, NULL, 0, 0 };
    items[n++] = (OverlayItem){ right, 5, 0, 0, GOLD, score, NULL, 0, 0 };
    items[n++] = (OverlayItem){ left, 8, bar, 4, DARK, NULL, NULL, 0, 0 };
    if (total > 0 && done > 0)
        items[n++] = (OverlayItem){ left, 8, bar * done / total, 4, done == total ? GOLD : GREEN, NULL, NULL, 0, 0 };

    // The scrollbar down the left edge.
    u32 track = HEIGHT - PROGRESS_H;
    if (count > BOX_ROWS)
    {
        u32 thumb = track * BOX_ROWS / count;
        if (thumb < 12)
            thumb = 12;
        items[n++] = (OverlayItem){ 3, PROGRESS_H, 3, track, DARK, NULL, NULL, 0, 0 };
        items[n++] = (OverlayItem){ 3, PROGRESS_H + (track - thumb) * scroll / ((count - BOX_ROWS) * BOX_H), 3, thumb, SCROLLBAR, NULL, NULL, 0, 0 };
    }
    else
        items[n++] = (OverlayItem){ 3, PROGRESS_H, 3, track, SCROLLBAR, NULL, NULL, 0, 0 };

    Overlay_DrawScreen(items, n);
}

// Microseconds as "12.3" (milliseconds).
static const char *Ms(char *out, u32 us)
{
    snprintf(out, 16, "%lu.%lu", (unsigned long)(us / 1000), (unsigned long)(us % 1000 / 100));
    return out;
}

void Menu_Stats(char *out, size_t size)
{
    u32  n = s_drawStats.draws ? s_drawStats.draws : 1;
    char t[6][16];
    snprintf(out, size, "%lu draws, avg %s ms (screen %s, flush %s, picture reads %s, shrinking %s; %lu of 240 rows), "
             "max %s ms, %lu with nothing new%s, %s, %lu KB free", (unsigned long)s_drawStats.draws,
             Ms(t[0], s_drawStats.totalUs / n), Ms(t[1], s_drawStats.screenUs / n), Ms(t[2], s_drawStats.flushUs / n),
             Ms(t[3], s_drawStats.readUs / n), Ms(t[4], s_drawStats.shrinkUs / n), (unsigned long)(s_drawStats.rows / n),
             Ms(t[5], s_drawStats.maxUs), (unsigned long)s_drawStats.unchanged, s_lastHadLook ? ", the theme's look" : "",
             s_hadSounds ? "sounds" : "no sounds", (unsigned long)(s_freeOpen / 1024));
}

// Touch doesn't need ir:rst, and hidExit would shut it down for the game (New 3DS: ZL, ZR, C-Stick).
bool hidShouldUseIrrst(void)
{
    return false;
}

static Result s_touchResult;

Result Menu_TouchResult(void)
{
    return s_touchResult;
}

static void FreePictures(void)
{
    if (s_iconsFile != 0)
        FSFILE_Close(s_iconsFile);
    s_iconsFile = 0;
    free(s_places);
    free(s_pictures);
    s_places = NULL;
    s_pictures = NULL;
    s_placeCount = 0;
}

// One of the game's files: in the folder its definitions came from (Achievements_Folder), else
// its folder in the games folder.
static void GameFile(u64 titleId, const char *name, char *path, size_t size)
{
    if (Achievements_Folder()[0] != '\0')
        snprintf(path, size, "%s/%s", Achievements_Folder(), name);
    else
        snprintf(path, size, ACHIEVEMENTS_GAMES "/%016llX/%s", (unsigned long long)titleId, name);
}

// Finds where the pictures of achievements ids[0..count) are in the game's icons.bin, if it has
// one; they're read as they're shown (Picture).
static void LoadPictures(u64 titleId, const char *const *ids, int count)
{
    char    path[64];
    u8      header[ICONS_HEADER_BYTES];
    u64     size = 0;
    u32     read = 0;

    GameFile(titleId, "icons.bin", path, sizeof(path));
    if (count == 0 || R_FAILED(FSUSER_OpenFileDirectly(&s_iconsFile, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                                       fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0)))
    {
        s_iconsFile = 0;
        return;
    }
    u32 indexBytes = 0;
    if (R_SUCCEEDED(FSFILE_GetSize(s_iconsFile, &size)) && size <= ICONS_FILE_MOST &&
        R_SUCCEEDED(FSFILE_Read(s_iconsFile, &read, 0, header, sizeof(header))) && read == sizeof(header))
        indexBytes = Icons_IndexBytes(header, (u32)size);
    u8 *index = indexBytes != 0 ? malloc(indexBytes) : NULL;
    s_places = index != NULL ? malloc((size_t)count * sizeof(IconsPlace)) : NULL;
    s_pictures = s_places != NULL ? malloc(PICTURE_SLOTS * sizeof(PictureSlot)) : NULL;
    bool found = s_pictures != NULL && R_SUCCEEDED(FSFILE_Read(s_iconsFile, &read, 0, index, indexBytes)) &&
                 read == indexBytes && Icons_Find(index, (u32)size, ids, count, s_places) > 0;
    free(index);
    if (!found)
    {
        FreePictures();
        return;
    }
    s_placeCount = count;
    for (int k = 0; k < PICTURE_SLOTS; k++)
        s_pictures[k] = (PictureSlot){ .achievement = -1 };
}

static void LoadGameIcons(u64 titleId, const char *const *ids, int count)
{
    char path[64];
    u32  length = 0;

    // Room for one byte more than the file should have (a longer file is wrong), and
    // the '\0' the file reader ends with.
    s_gameIcons = malloc(ICON_FILE_BYTES + 2);
    GameFile(titleId, "trophy.bin", path, sizeof(path));
    s_hasGameIcons = s_gameIcons != NULL && Platform_ReadFile(path, (char *)s_gameIcons, ICON_FILE_BYTES + 1, &length)
                     && length == ICON_FILE_BYTES;
    LoadPictures(titleId, ids, count);
}

static void FreeGameIcons(void)
{
    free(s_gameIcons);
    s_gameIcons = NULL;
    s_hasGameIcons = false;
    FreePictures();
}

// The scroll (in whole boxes) that keeps box `selected` on the screen, starting from scroll.
static int ScrollToShow(int scroll, int selected)
{
    if (selected * s_geo.pitch < scroll)
        return selected * s_geo.pitch;
    if ((selected + 1) * s_geo.pitch > scroll + s_geo.view)
        return (selected + 1) * s_geo.pitch - s_geo.view;
    return scroll;
}

// Up/Down move the selection one box, Left/Right or L/R one page.
static int Direction(u32 keys)
{
    if (keys & KEY_DUP)     return -1;
    if (keys & KEY_DDOWN)   return 1;
    if (keys & KEY_DLEFT)   return -s_geo.rows;
    if (keys & KEY_DRIGHT)  return s_geo.rows;
    if (keys & KEY_L)       return -s_geo.rows;
    if (keys & KEY_R)       return s_geo.rows;
    return 0;
}

bool Menu_Open(Handle game, u64 titleId, const char *blockedWhy, const char *blockedAdvice)
{
    static const char  *names[MAX_ACHIEVEMENTS], *descriptions[MAX_ACHIEVEMENTS], *ids[MAX_ACHIEVEMENTS];
    static u16          points[MAX_ACHIEVEMENTS];
    static bool         unlocked[MAX_ACHIEVEMENTS], missable[MAX_ACHIEVEMENTS];
    static u8           partsDone[MAX_ACHIEVEMENTS], partsTotal[MAX_ACHIEVEMENTS];

    memset(&s_drawStats, 0, sizeof(s_drawStats));
    // Blocked: no list, so nothing to select, open or scroll.
    int count = blockedWhy != NULL ? 0 : Achievements_List(names, unlocked, MAX_ACHIEVEMENTS);
    Achievements_Descriptions(descriptions, MAX_ACHIEVEMENTS);
    Achievements_Points(points, MAX_ACHIEVEMENTS);
    Achievements_Missable(missable, MAX_ACHIEVEMENTS);
    Achievements_Parts(partsDone, partsTotal, MAX_ACHIEVEMENTS);
    CountUp(count);
    LoadGameIcons(titleId, ids, Achievements_Ids(ids, MAX_ACHIEVEMENTS) == count ? count : 0);
    LoadLook();
    int maxScroll = count > s_geo.rows ? (count - s_geo.rows) * s_geo.pitch : 0;

    // Touch comes from the HID service; without it the buttons still work. Not
    // blocking: the service's port can be full.
    srvSetBlockingPolicy(true);
    s_touchResult = hidInit();
    bool hasTouch = R_SUCCEEDED(s_touchResult);
    srvSetBlockingPolicy(false);

    if (R_FAILED(svcControlProcess(game, PROCESSOP_SCHEDULE_THREADS, 1, 0)))
    {
        if (hasTouch)
            hidExit();
        FreeLook();
        FreeGameIcons();
        FreeCounts();
        return false;
    }

    // The app's sounds (sfx.h), as in its own list: these are in memory while the menu is open.
    static const SfxId LIST_SOUNDS[] = { SFX_TICK, SFX_SELECT, SFX_BACK, SFX_BUMP };   // the first ones first
    static const SfxId BLOCKED_SOUNDS[] = { SFX_ERROR, SFX_BACK };
    if (blockedWhy != NULL)
        s_hadSounds = Sfx_Load(BLOCKED_SOUNDS, sizeof(BLOCKED_SOUNDS) / sizeof(BLOCKED_SOUNDS[0]), "menu");
    else
        s_hadSounds = Sfx_Load(LIST_SOUNDS, sizeof(LIST_SOUNDS) / sizeof(LIST_SOUNDS[0]), "menu");
    s_freeOpen = Heap_SystemFree();     // what's left with the look, pictures and sounds loaded
    Sfx_Play(blockedWhy != NULL ? SFX_ERROR : SFX_SELECT);

    int     scroll = 0;             // in pixels
    int     selected = 0;           // the achievement with the white outline
    bool    details = false;        // it's shown in full (A)
    bool    touching = false;       // a touch that began on the list is still down
    bool    touchMoved = false;     // and it has moved: a drag, not a tap
    int     touchY = 0, touchScroll = 0;
    bool    closeArmed = false;
    bool    redraw = true;
    u32     previous = Buttons();   // the hotkey's own Left isn't a press
    u64     repeatAt = 0;           // 0 until a direction is pressed in the menu
    u64     lastDraw = 0;
    u32     lastBuffer = 0;

    while (true)
    {
        u32 held = Buttons();
        u32 pressed = held & ~previous;
        u64 now = osGetTime();
        previous = held;

        // The hotkey that opened the menu is still held at first. In the full view, B goes
        // back to the list; otherwise B or Select closes the menu.
        if (!(held & CLOSE_KEYS))
            closeArmed = true;
        if (closeArmed && (pressed & CLOSE_KEYS))
        {
            if (!(details && (pressed & KEY_B)))
                break;
            details = false;
            redraw = true;
            Sfx_Play(SFX_BACK);
        }

        // A shows the selected achievement in full (the hotkey's own A isn't a press).
        if ((pressed & KEY_A) && !details && count > 0)
        {
            details = true;
            PartsForget();
            touching = false;
            redraw = true;
            Sfx_Play(SFX_SELECT);
        }

        int  move = 0;
        bool fresh = false;         // pressed now, not repeating while held
        if (pressed & DIRECTION_KEYS)
        {
            move = Direction(pressed);
            repeatAt = now + 400;
            fresh = true;
        }
        else if ((held & DIRECTION_KEYS) && repeatAt != 0 && now >= repeatAt)
        {
            move = Direction(held);
            repeatAt = now + 80;
        }

        // In the list, Up/Down move the selection a box and the others a page, and the list
        // scrolls (by whole boxes) only to keep it on the screen. In the full view, Up/Down
        // show the achievement before or after (the list follows), and the others page through
        // its parts when they don't all fit.
        int next = scroll;
        if (move != 0 && count > 0)
        {
            int  was = selected;
            bool page = move == s_geo.rows || move == -s_geo.rows;
            if (details)
            {
                if (!page)
                    selected += move;
                else if (s_partsFor == selected && s_partsLines > s_partsRows)
                {
                    int before = s_partsScroll, most = s_partsLines - s_partsRows;
                    s_partsScroll += move > 0 ? s_partsRows : -s_partsRows;
                    s_partsScroll = s_partsScroll < 0 ? 0 : s_partsScroll > most ? most : s_partsScroll;
                    if (s_partsScroll != before)
                    {
                        redraw = true;
                        Sfx_Play(SFX_TICK);
                    }
                    else if (fresh)
                        Sfx_Play(SFX_BUMP);
                }
            }
            else
            {
                const int pitch = s_geo.pitch;
                int firstShown = (scroll + pitch - 1) / pitch, lastShown = (scroll + s_geo.view) / pitch - 1;
                if (page)
                    next = ((scroll + pitch / 2) / pitch + move) * pitch;
                if (!page && selected < firstShown)
                    selected = firstShown;          // dragged off the screen: start from what's shown
                else if (!page && selected > lastShown)
                    selected = lastShown;
                else
                    selected += move;
            }
            selected = selected < 0 ? 0 : selected > count - 1 ? count - 1 : selected;
            next = ScrollToShow(next, selected);
            if (selected != was)
            {
                if (details)
                    PartsForget();          // its parts from the first
                redraw = true;
                Sfx_Play(SFX_TICK);
            }
            else if (fresh && !(details && page))
                Sfx_Play(SFX_BUMP);         // already the first or last (not while held: it would repeat)
        }

        // Dragging on the touch screen moves the list with the stylus; a tap (a touch that
        // hardly moves) on an achievement shows it in full. There, dragging moves its parts (when
        // they don't all fit) line by line, and a tap goes back.
        if (hasTouch)
        {
            hidScanInput();
            u32 down = hidKeysDown(), up = hidKeysUp();
            touchPosition touch;
            hidTouchRead(&touch);
            if (down & KEY_TOUCH)
            {
                touching = true;
                touchMoved = false;
                touchY = touch.py;
                touchScroll = details ? s_partsScroll : scroll;
            }
            if (touching && (hidKeysHeld() & KEY_TOUCH))
            {
                if (abs(touch.py - touchY) > TAP_SLOP)
                    touchMoved = true;
                if (!details)
                    next = touchScroll + touchY - touch.py;
                else if (touchMoved && s_partsFor == selected && s_partsLines > s_partsRows)
                {
                    int most = s_partsLines - s_partsRows, line = touchScroll + (touchY - touch.py) / s_partsLineH;
                    line = line < 0 ? 0 : line > most ? most : line;
                    if (line != s_partsScroll)
                    {
                        s_partsScroll = line;
                        redraw = true;
                        Sfx_Play(SFX_TICK);
                    }
                }
            }
            if (touching && (up & KEY_TOUCH))
            {
                touching = false;
                int i = (scroll + touchY - s_geo.top) / s_geo.pitch;
                if (details && !touchMoved)
                {
                    details = false;
                    redraw = true;
                    Sfx_Play(SFX_BACK);
                }
                else if (!details && !touchMoved && touchY >= s_geo.top && touchY < s_geo.top + s_geo.view && i < count)
                {
                    selected = i;
                    details = true;
                    PartsForget();
                    redraw = true;
                    Sfx_Play(SFX_SELECT);
                }
            }
        }

        if (next < 0)
            next = 0;
        if (next > maxScroll)
            next = maxScroll;
        if (next != scroll)
        {
            scroll = next;
            redraw = true;
        }

        // Only what changed is drawn again (overlay.c), except every so often, in case something else
        // wrote over the screen, and when it's another buffer.
        u32  buffer = Overlay_Buffer();
        bool again = buffer != lastBuffer || now - lastDraw >= (s_hasLook ? LOOK_REDRAW_MS : REDRAW_MS);
        if (redraw || again)
        {
            u64 drawStart = svcGetSystemTick();
            if (again)
                Overlay_ForgetScreen(false);
            if (blockedWhy != NULL && s_hasLook)
                DrawLookBlocked(blockedWhy, blockedAdvice);
            else if (blockedWhy != NULL)
                DrawBlocked(blockedWhy, blockedAdvice);
            else if (details && s_hasLook)
                DrawLookDetails(names, descriptions, points, unlocked, missable, partsTotal, count, selected);
            else if (details)
                DrawDetails(names, descriptions, points, unlocked, missable, partsTotal, count, selected);
            else if (s_hasLook)
                DrawLook(names, descriptions, points, unlocked, missable, partsDone, partsTotal, count, scroll, selected);
            else
                Draw(names, descriptions, points, unlocked, missable, partsDone, partsTotal, count, scroll, selected);
            u32 us = MicrosecondsSince(drawStart), screenUs, flushUs, rows;
            Overlay_ScreenTimes(&screenUs, &flushUs, &rows);
            s_drawStats.draws++;
            s_drawStats.totalUs += us;
            s_drawStats.maxUs = us > s_drawStats.maxUs ? us : s_drawStats.maxUs;
            s_drawStats.screenUs += screenUs;
            s_drawStats.flushUs += flushUs;
            s_drawStats.rows += rows;
            s_drawStats.unchanged += rows == 0;
            redraw = false;
            lastBuffer = buffer;
            lastDraw = now;
        }
        svcSleepThread(TICK_NS);
    }

    // Keeps the buttons that closed the menu from reaching the game.
    Sfx_Play(SFX_BACK);
    while (Buttons() != 0)
        svcSleepThread(TICK_NS);

    if (hasTouch)
        hidExit();
    svcControlProcess(game, PROCESSOP_SCHEDULE_THREADS, 0, 0);
    Overlay_ForgetScreen(true);
    FreeLook();
    FreeGameIcons();
    FreeCounts();
    Sfx_Release();          // freed once the last sound is over (main.c's Sfx_Poll)
    return true;
}
