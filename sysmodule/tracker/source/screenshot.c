// Screenshots when an achievement unlocks (the app's Screenshots setting).
//
// The files are Luma's own screenshot's (Rosalina's "Take screenshot": Luma3DS
// sysmodules/rosalina/source/menus.c and draw.c): 24-bit BMPs in /luma/screenshots named by the
// time, <date>_<time>.<ms>_top.bmp, _bot.bmp and, with 3D on, _top_right.bmp; the same header and
// colour conversions; the top screen's 800-pixel mode saved as 800x480 (each row twice). Rosalina's
// can't be asked for: it runs inside Rosalina's process, and no service of Luma's takes one. Always
// on the SD card (Rosalina writes to the NAND when Luma runs from there; nothing here does).
//
// Taken with the game going on, the way Luma3DS-Flashback's recorder captures frames
// (flashback_framebuffer.c). A game draws each frame into a buffer that isn't on screen and then
// shows it, so the buffer on a screen stays as it is until the game swaps in another. Each screen
// is copied as it is in memory (its columns, in its own format: about as fast as memory goes, so a
// swap seldom lands in it), in pieces, with a look at the screen's registers before each piece and
// after the last. A copy that a swap lands in is thrown away and done again on the buffer swapped
// in, which then has a whole frame's time before the next swap. Between the pieces the banner's
// own check runs (tick), so it stays on the bottom screen while it's copied.
//
// Turning the copies into BMPs and writing them happens on a thread of its own, below the
// tracker's priority, with the files' FS priority behind the game's own reads (as Flashback's ring
// file), while the game and the banner go on. Only when there isn't memory to hold the copies
// (heap.h's reserve) is the game paused instead, as Rosalina's menu pauses it: the screens are then
// read and written a piece at a time while it waits.

#include "screenshot.h"

#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Luma3DS kernel extension (csvc.s).
Result svcCustomBackdoor(void *func, ...);
void   svcFlushDataCacheRange(void *address, u32 length);
Result svcControlProcess(Handle process, u32 op, u32 varg2, u32 varg3);

#define PROCESSOP_SCHEDULE_THREADS  5       // lock (1) / unlock (0) all of a process's threads
#define SETTLE_NS           (40 * 1000 * 1000LL)    // paused: two frames for a swap asked for just before
#define SCREEN_HEIGHT       240
#define HEADER_SIZE         0x40            // Rosalina's 54-byte header, padded to where the pixels start
#define ROWS_EACH_CALL      32              // paused: framebuffer rows converted in one kernel-mode call
#define PIECE_MOST          (64 * 1024)     // the files are written a piece at a time: the most memory for one
#define PIECE_LEAST         (8 * 1024)      // and the least (one row of the 800-pixel mode twice: 4,800 bytes)
#define COPIES              4               // copies of a screen tried; the last is kept even if a swap lands in it
#define PIECES              20              // a screen's copy is made in this many pieces (as Flashback's capture)
#define WRITER_STACK        0x1000
#define WRITER_PRIORITY     59              // below the tracker's own (58), as Flashback's writer
#define FILE_PRIORITY       8               // FSFILE_SetPriority: behind the game's own reads (Flashback's)
#define ALREADY_THERE       0xC82044BE      // FS: the folder exists
#define SHORT_WRITE         ((Result)0xE0000201)    // the tracker's own: fewer bytes written than asked

// LCD registers through Luma's global physical mapping (PA | bit 31), as overlay.c reads them.
// Only read in kernel mode. (A host test can define REG32 itself.)
#ifndef REG32
#define REG32(pa)           (*(vu32 *)((pa) | (1u << 31)))
#endif
#define FB_TOP_LEFT_1       0x10400468
#define FB_TOP_LEFT_2       0x1040046C
#define FB_TOP_FMT          0x10400470
#define FB_TOP_SEL          0x10400478
#define FB_TOP_STRIDE       0x10400490
#define FB_TOP_RIGHT_1      0x10400494
#define FB_TOP_RIGHT_2      0x10400498
#define FB_BOTTOM_1         0x10400568
#define FB_BOTTOM_2         0x1040056C
#define FB_BOTTOM_FMT       0x10400570
#define FB_BOTTOM_SEL       0x10400578
#define FB_BOTTOM_STRIDE    0x10400590
#define FMT_3D              BIT(5)          // the top screen shows both eyes
#define FMT_400             BIT(6)          // 400 pixels across; with neither bit, the 800-pixel mode

static const u8 BYTES_PER_PIXEL[8] = { 4, 3, 2, 2, 2, 0, 0, 0 };

typedef struct
{
    const char *suffix;     // of the file's name: "top", "bot" or "top_right"
    bool        top;        // on the top screen
    u32         pa;         // the buffer on screen
    u32         shownPa;    // what the screen's registers say it shows (the left eye's, for the right)
    u32         fmtReg;     // the screen's format register
    u32         fmt, bpp, stride;
    u32         width;      // 320, 400, or 800 (the top screen's 800-pixel mode)
    u32         scale;      // picture rows per framebuffer row: 2 in the 800-pixel mode (800x480)
    u32         keep;       // bytes a pixel is copied as: 3 (BGR8, and RGBA8 without its alpha) or 2 (as it is)
    u32         offset;     // where its copy is in held: columns of SCREEN_HEIGHT pixels, as in the framebuffer
    u32         bytes;      // the picture's pixels in the file (3 bytes each), without the header
    char        path[80];
} Shot;

// What the screens show (ScreensKernel).
typedef struct
{
    Shot shots[3];
    u32  count;
} Look;

static struct
{
    bool        taken;      // since the last Screenshot_Report
    char        stamp[48];  // the files' names start with it: the date and time, as Rosalina's
    Shot        shots[3];
    u32         count;
    u8         *held;       // the screens' copies (NULL: none, e.g. written while the game was paused)
    u8         *piece;      // a few of a picture's rows at a time, as they're written
    u32         pieceSize;
    const char *failed;     // what went wrong (NULL: nothing)
    Result      result;
    u32         saved;      // files written
    bool        copied;     // copied with the game going on
    u32         copyMs, copies, screens;    // copying: how long, copies started, screens copied
    bool        torn;       // a swap landed in a screen's last copy (kept anyway)
    bool        paused;     // not enough memory to hold them: the game was paused while they were written
    u32         pausedMs;
    Thread      writer;     // writing them (NULL: not started)
    volatile bool written;  // the writer is done
    bool        wrote;      // writing was tried
    u32         writeMs;
} s_shot;

// ---- Kernel mode

// Physical memory a framebuffer can be in (VRAM or FCRAM), as overlay.c's.
static bool IsFramebuffer(u32 pa, u32 size)
{
    return (pa >= 0x18000000 && pa + size <= 0x18600000) || (pa >= 0x20000000 && pa + size <= 0x30000000);
}

static u32 TopShown(void)
{
    return (REG32(FB_TOP_SEL) & 1) ? REG32(FB_TOP_LEFT_2) : REG32(FB_TOP_LEFT_1);
}

static u32 BottomShown(void)
{
    return (REG32(FB_BOTTOM_SEL) & 1) ? REG32(FB_BOTTOM_2) : REG32(FB_BOTTOM_1);
}

static void AddShot(Look *look, const char *suffix, bool top, u32 pa, u32 shownPa, u32 format, u32 stride, u32 width)
{
    u32 fmt = format & 7, bpp = BYTES_PER_PIXEL[fmt];
    if (bpp == 0 || stride < SCREEN_HEIGHT * bpp || !IsFramebuffer(pa, width * stride))
        return;
    Shot *s = &look->shots[look->count++];
    memset(s, 0, sizeof(*s));
    s->suffix = suffix, s->top = top, s->pa = pa, s->shownPa = shownPa, s->fmtReg = format;
    s->fmt = fmt, s->bpp = bpp, s->stride = stride, s->width = width, s->scale = width > 400 ? 2 : 1;
    s->keep = bpp >= 3 ? 3 : 2;
    s->bytes = 3 * width * SCREEN_HEIGHT * s->scale;
}

// What each screen shows, as Rosalina's Draw_GetCurrentScreenInfo and
// Draw_GetCurrentFramebufferAddress find it (each screen's own select register here).
static void ScreensKernel(Look *look)
{
    u32  topFmt = REG32(FB_TOP_FMT);
    bool second = (REG32(FB_TOP_SEL) & 1) != 0;
    u32  left = TopShown();
    u32  right = second ? REG32(FB_TOP_RIGHT_2) : REG32(FB_TOP_RIGHT_1);
    bool is3d = (topFmt & FMT_3D) != 0;
    u32  topWidth = is3d || (topFmt & FMT_400) ? 400 : 800;
    u32  bottom = BottomShown();

    look->count = 0;
    AddShot(look, "top", true, left, left, topFmt, REG32(FB_TOP_STRIDE), topWidth);
    AddShot(look, "bot", false, bottom, bottom, REG32(FB_BOTTOM_FMT), REG32(FB_BOTTOM_STRIDE), 320);
    if (is3d && right != left)
        AddShot(look, "top_right", true, right, left, topFmt, REG32(FB_TOP_STRIDE), topWidth);
}

// The screen still shows what it did when it was looked at (Flashback's flashbackScreenChanged):
// the same buffer, in the same format (and for the top screen, the same 3D and 800-pixel mode).
static bool StillShown(const Shot *s)
{
    u32 fmtReg = REG32(s->top ? FB_TOP_FMT : FB_BOTTOM_FMT);
    return (s->top ? TopShown() : BottomShown()) == s->shownPa
           && ((fmtReg ^ s->fmtReg) & (s->top ? 7 | FMT_3D | FMT_400 : 7)) == 0;
}

typedef struct
{
    const Shot *shot;
    u32         col, cols;  // the columns to copy (none: only the look at the registers)
    u8         *out;        // the screen's copy
    u32         kernPaToVa;
    bool        readOn;     // copy even if the screen changed (its last copy)
    bool        changed;    // out: the screen shows something else now
} CopyArgs;

// Looks at the screen, then (if it still shows the same) copies columns of its buffer as they are:
// whole columns at once, as they lie in memory. RGBA8 loses its alpha (a BMP has none), so its
// copy is BGR8's bytes.
static void CopyKernel(CopyArgs *a)
{
    const Shot *s = a->shot;
    a->changed = !StillShown(s);
    if (a->changed && !a->readOn)
        return;
    const u8 *fb = (const u8 *)(uintptr_t)(s->pa + a->kernPaToVa);
    u32       column = SCREEN_HEIGHT * s->keep;
    for (u32 x = a->col; x < a->col + a->cols; x++)
    {
        const u8 *src = fb + x * s->stride;
        u8       *dst = a->out + x * column;
        if (s->fmt != GSP_RGBA8_OES)
            memcpy(dst, src, column);
        else
            for (u32 y = 0; y < SCREEN_HEIGHT; y++, src += 4, dst += 3)
            {
                u32 px = *(const u32 *)src;     // bytes A, B, G, R
                dst[0] = (u8)(px >> 8), dst[1] = (u8)(px >> 16), dst[2] = (u8)(px >> 24);
            }
    }
}

// ---- Pixels to a BMP's rows

typedef struct
{
    const u8 *base;         // column 0, at the screen's bottom row
    u32       columnStep;   // bytes from one column to the next
    u32       pixelStep;    // and from one row to the next
    u32       fmt, width, scale;
    u32       row, rows;    // framebuffer rows: 0 is the screen's bottom, as a BMP's first row
    u8       *out;
} ConvertArgs;

// One pixel to a BMP's blue, green, red: Rosalina's Draw_ConvertPixelToBGR8.
static inline __attribute__((always_inline)) void ToBgr(const u8 *p, u32 fmt, u8 *out)
{
    u32 v = p[0] | p[1] << 8, r, g, b;
    switch (fmt)
    {
        case GSP_RGBA8_OES:
            out[0] = p[1], out[1] = p[2], out[2] = p[3];
            return;
        case GSP_BGR8_OES:
            out[0] = p[0], out[1] = p[1], out[2] = p[2];
            return;
        case GSP_RGB565_OES:
            b = v & 0x1F, g = (v >> 5) & 0x3F, r = (v >> 11) & 0x1F;
            out[0] = (u8)(b << 3 | b >> 2), out[1] = (u8)(g << 2 | g >> 4), out[2] = (u8)(r << 3 | r >> 2);
            return;
        case GSP_RGB5_A1_OES:
            b = (v >> 1) & 0x1F, g = (v >> 6) & 0x1F, r = (v >> 11) & 0x1F;
            out[0] = (u8)(b << 3 | b >> 2), out[1] = (u8)(g << 3 | g >> 2), out[2] = (u8)(r << 3 | r >> 2);
            return;
        default:    // GSP_RGBA4_OES
            b = (v >> 4) & 0xF, g = (v >> 8) & 0xF, r = (v >> 12) & 0xF;
            out[0] = (u8)(b << 4 | b), out[1] = (u8)(g << 4 | g), out[2] = (u8)(r << 4 | r);
            return;
    }
}

// A column at a time (both a framebuffer and a copy of one hold the screen by columns), each pixel
// to its row of the picture; the format fixed in each call, so the compiler makes a loop for each.
static inline __attribute__((always_inline)) void ConvertAs(const ConvertArgs *a, u32 fmt)
{
    u32 line = 3 * a->width;
    for (u32 x = 0; x < a->width; x++)
    {
        const u8 *src = a->base + x * a->columnStep + a->row * a->pixelStep;
        u8       *dst = a->out + 3 * x;
        for (u32 j = 0; j < a->rows; j++, src += a->pixelStep)
        {
            u8 bgr[3];
            ToBgr(src, fmt, bgr);
            for (u32 k = 0; k < a->scale; k++, dst += line)
                dst[0] = bgr[0], dst[1] = bgr[1], dst[2] = bgr[2];
        }
    }
}

static void Convert(const ConvertArgs *a)
{
    switch (a->fmt)
    {
        case GSP_RGBA8_OES:     ConvertAs(a, GSP_RGBA8_OES); break;
        case GSP_BGR8_OES:      ConvertAs(a, GSP_BGR8_OES); break;
        case GSP_RGB565_OES:    ConvertAs(a, GSP_RGB565_OES); break;
        case GSP_RGB5_A1_OES:   ConvertAs(a, GSP_RGB5_A1_OES); break;
        default:                ConvertAs(a, GSP_RGBA4_OES); break;
    }
}

// Kernel mode: from the framebuffer itself (the game paused).
static void ConvertKernel(const ConvertArgs *a)
{
    Convert(a);
}

// ---- The pictures

// Kernel virtual address of physical memory (as overlay.c's).
static u32 KernPaToVa(void)
{
    return GET_VERSION_MINOR(osGetKernelVersion()) < 44 ? 0xD0000000 : 0xC0000000;
}

// Lets the next reads see what the GPU wrote (the cache may hold older copies of the buffer).
static void Flush(const Shot *s)
{
    svcFlushDataCacheRange((void *)(uintptr_t)(s->pa + KernPaToVa()), s->width * s->stride);
}

// Framebuffer rows [row, row + rows) of a picture into out: from its copy, or (none) from the
// framebuffer, a few rows per kernel-mode call.
static void Rows(const Shot *s, u32 row, u32 rows, u8 *out)
{
    ConvertArgs a = { .width = s->width, .scale = s->scale, .row = row, .rows = rows, .out = out };
    if (s_shot.held != NULL)
    {
        a.base = s_shot.held + s->offset;
        a.columnStep = SCREEN_HEIGHT * s->keep, a.pixelStep = s->keep;
        a.fmt = s->keep == 3 ? GSP_BGR8_OES : s->fmt;
        Convert(&a);
        return;
    }
    a.base = (const u8 *)(uintptr_t)(s->pa + KernPaToVa());
    a.columnStep = s->stride, a.pixelStep = s->bpp, a.fmt = s->fmt;
    for (u32 done = 0; done < rows; done += a.rows)
    {
        a.row = row + done;
        a.rows = rows - done < ROWS_EACH_CALL ? rows - done : ROWS_EACH_CALL;
        a.out = out + done * s->scale * 3 * s->width;
        svcCustomBackdoor(ConvertKernel, &a);
    }
}

static void Put32(u8 *p, u32 v)
{
    p[0] = (u8)v, p[1] = (u8)(v >> 8), p[2] = (u8)(v >> 16), p[3] = (u8)(v >> 24);
}

// Rosalina's Draw_CreateBitmapHeader: 24 bits a pixel, rows from the bottom up.
static void MakeHeader(u8 *h, u32 width, u32 height)
{
    static const u8 TEMPLATE[54] = {
        0x42, 0x4D, 0xCC, 0xCC, 0xCC, 0xCC, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,
        0x28, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0x01, 0x00, 0x18, 0x00, 0x00,
        0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0x12, 0x0B, 0x00, 0x00, 0x12, 0x0B, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    memcpy(h, TEMPLATE, sizeof(TEMPLATE));
    memset(h + sizeof(TEMPLATE), 0, HEADER_SIZE - sizeof(TEMPLATE));
    Put32(h + 2, HEADER_SIZE + 3 * width * height);
    Put32(h + 0x12, width);
    Put32(h + 0x16, height);
    Put32(h + 0x22, 3 * width * height);
}

// The time as Rosalina names its screenshots (dateTimeToString): 2026-12-11_14-03-22.123.
// osGetTime() is milliseconds since 1900 by the console's clock.
static void Stamp(char *out, u32 size, u64 msSince1900)
{
    u32 ms = (u32)(msSince1900 % 86400000ULL);
    // Days since 0000-03-01 (Howard Hinnant's civil_from_days; 1900-01-01 is 25,567 days before 1970).
    u32 z = (u32)(msSince1900 / 86400000ULL) - 25567 + 719468;
    u32 era = z / 146097, doe = z - era * 146097;
    u32 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    u32 doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    u32 mp = (5 * doy + 2) / 153;
    u32 day = doy - (153 * mp + 2) / 5 + 1, month = mp < 10 ? mp + 3 : mp - 9;
    u32 year = yoe + era * 400 + (month <= 2);
    snprintf(out, size, "%04lu-%02lu-%02lu_%02lu-%02lu-%02lu.%03lu", (unsigned long)year, (unsigned long)month,
             (unsigned long)day, (unsigned long)(ms / 3600000), (unsigned long)(ms / 60000 % 60),
             (unsigned long)(ms / 1000 % 60), (unsigned long)(ms % 1000));
}

static Result WriteAt(Handle file, u64 offset, const void *data, u32 length)
{
    u32    written = 0;
    Result res = FSFILE_Write(file, &written, offset, data, length, 0);
    return R_SUCCEEDED(res) && written != length ? SHORT_WRITE : res;
}

// The SD card with /luma/screenshots made if it isn't there.
static Result OpenFolder(FS_Archive *archive)
{
    Result res = FSUSER_OpenArchive(archive, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""));
    if (R_FAILED(res))
        return res;
    res = FSUSER_CreateDirectory(*archive, fsMakePath(PATH_ASCII, SCREENSHOT_FOLDER), 0);
    if (res == (Result)ALREADY_THERE)
        res = 0;
    if (R_FAILED(res))
        FSUSER_CloseArchive(*archive);
    return res;
}

// One picture's file, a piece at a time. A file that couldn't be written whole is deleted.
static Result WriteShot(FS_Archive archive, const Shot *s)
{
    Handle file;
    Result res = FSUSER_OpenFile(&file, archive, fsMakePath(PATH_ASCII, s->path), FS_OPEN_CREATE | FS_OPEN_WRITE, 0);
    if (R_FAILED(res))
        return res;
    FSFILE_SetPriority(file, FILE_PRIORITY);
    if (s_shot.held == NULL)
        Flush(s);

    u8 header[HEADER_SIZE];
    MakeHeader(header, s->width, SCREEN_HEIGHT * s->scale);
    res = WriteAt(file, 0, header, HEADER_SIZE);
    u32 line = 3 * s->width * s->scale;     // the picture's bytes for one framebuffer row
    u32 each = s_shot.pieceSize / line;
    for (u32 row = 0, rows; row < SCREEN_HEIGHT && R_SUCCEEDED(res); row += rows)
    {
        rows = each < SCREEN_HEIGHT - row ? each : SCREEN_HEIGHT - row;
        Rows(s, row, rows, s_shot.piece);
        res = WriteAt(file, HEADER_SIZE + row * line, s_shot.piece, rows * line);
    }
    FSFILE_Close(file);
    if (R_FAILED(res))
        FSUSER_DeleteFile(archive, fsMakePath(PATH_ASCII, s->path));
    return res;
}

static void WriteShots(void)
{
    FS_Archive archive;
    s_shot.wrote = true;
    if (R_FAILED(s_shot.result = OpenFolder(&archive)))
    {
        s_shot.failed = "couldn't open " SCREENSHOT_FOLDER;
        return;
    }
    for (u32 i = 0; i < s_shot.count; i++)
    {
        if (R_FAILED(s_shot.result = WriteShot(archive, &s_shot.shots[i])))
        {
            s_shot.failed = "couldn't write a file";
            break;
        }
        s_shot.saved++;
    }
    FSUSER_CloseArchive(archive);
}

static void WriterMain(void *unused)
{
    (void)unused;
    u64 from = osGetTime();
    WriteShots();
    s_shot.writeMs = (u32)(osGetTime() - from);
    s_shot.written = true;
}

// What the screens show now, with each picture's place in held and its file's name.
static void LookNow(void)
{
    Look look;
    svcCustomBackdoor(ScreensKernel, &look);
    u32 offset = 0;
    s_shot.count = look.count;
    for (u32 i = 0; i < look.count; i++)
    {
        Shot *s = &s_shot.shots[i];
        *s = look.shots[i];
        s->offset = offset;
        offset += SCREEN_HEIGHT * s->keep * s->width;
        snprintf(s->path, sizeof(s->path), SCREENSHOT_FOLDER "/%s_%s.bmp", s_shot.stamp, s->suffix);
    }
}

static u32 HeldSize(void)
{
    u32 size = 0;
    for (u32 i = 0; i < s_shot.count; i++)
        size += SCREEN_HEIGHT * s_shot.shots[i].keep * s_shot.shots[i].width;
    return size;
}

// After a swap: the buffers a screen shows now. False if it changed more than its buffers (its format,
// 3D, the 800-pixel mode), which its copy has no room for.
static bool LookAgain(bool top)
{
    Look look;
    svcCustomBackdoor(ScreensKernel, &look);
    u32 had = 0, has = 0;
    for (u32 i = 0; i < look.count; i++)
        has += look.shots[i].top == top;
    for (u32 i = 0; i < s_shot.count; i++)
    {
        Shot *s = &s_shot.shots[i];
        if (s->top != top)
            continue;
        had++;
        const Shot *now = NULL;
        for (u32 j = 0; j < look.count && now == NULL; j++)
            if (strcmp(look.shots[j].suffix, s->suffix) == 0)
                now = &look.shots[j];
        if (now == NULL || now->fmt != s->fmt || now->stride != s->stride || now->width != s->width)
            return false;
        s->pa = now->pa, s->shownPa = now->shownPa, s->fmtReg = now->fmtReg;
    }
    return had == has;
}

// Copies one screen (the top one with both eyes) into held, again after each swap that lands in a copy.
static bool CopyScreen(bool top, void (*tick)(void))
{
    u32 kernPaToVa = KernPaToVa();
    for (u32 copy = 1; ; copy++)
    {
        bool last = copy == COPIES, changed = false;
        // After a swap: the banner into the buffer swapped in (one new to the address registers is
        // only checked the tick after). Then where what the screen shows is now (it may have
        // changed since it was looked at, e.g. while the other screen was copied).
        if (copy > 1)
            tick(), tick();
        if (!LookAgain(top))
            return false;
        for (u32 i = 0; i < s_shot.count; i++)
            if (s_shot.shots[i].top == top)
                Flush(&s_shot.shots[i]);
        s_shot.copies++;
        for (u32 i = 0; i < s_shot.count && !changed; i++)
        {
            const Shot *s = &s_shot.shots[i];
            if (s->top != top)
                continue;
            CopyArgs a = { .shot = s, .out = s_shot.held + s->offset, .kernPaToVa = kernPaToVa, .readOn = last };
            u32      piece = (s->width + PIECES - 1) / PIECES;
            for (a.col = 0; ; a.col += a.cols)
            {
                a.cols = a.col >= s->width ? 0 : s->width - a.col < piece ? s->width - a.col : piece;
                svcCustomBackdoor(CopyKernel, &a);
                if (a.changed && !last)
                {
                    changed = true;
                    break;
                }
                s_shot.torn |= a.changed;
                if (a.cols == 0)
                    break;
                tick();         // (the banner stays on the bottom screen meanwhile)
            }
        }
        if (!changed)
            return true;
    }
}

// Not enough memory to hold the copies: the game paused while the pictures are written (as Rosalina's
// own screenshot is), a piece at a time.
static void TakePaused(Handle game, void (*tick)(void))
{
    for (s_shot.pieceSize = PIECE_MOST; s_shot.pieceSize >= PIECE_LEAST; s_shot.pieceSize /= 2)
        if ((s_shot.piece = malloc(s_shot.pieceSize)) != NULL)
            break;
    if (s_shot.piece == NULL)
    {
        s_shot.pieceSize = 0;
        s_shot.failed = "not enough memory";
        return;
    }

    u64 start = osGetTime();
    if (R_FAILED(s_shot.result = svcControlProcess(game, PROCESSOP_SCHEDULE_THREADS, 1, 0)))
        s_shot.failed = "couldn't pause the game";
    else
    {
        // A swap of buffers the game asked for just before still shows at the next VBlank.
        svcSleepThread(SETTLE_NS);
        tick(), tick();
        LookNow();
        if (s_shot.count == 0)
            s_shot.failed = "no screen to save";
        else
            WriteShots();
        svcControlProcess(game, PROCESSOP_SCHEDULE_THREADS, 0, 0);
        s_shot.paused = true;
        s_shot.pausedMs = (u32)(osGetTime() - start);
    }
    free(s_shot.piece);
    s_shot.piece = NULL;
}

// Appends to out (cut at its end).
static void Add(char *out, u32 size, u32 *n, const char *format, ...)
{
    if (*n + 1 >= size)
        return;
    va_list args;
    va_start(args, format);
    int k = vsnprintf(out + *n, size - *n, format, args);
    va_end(args);
    *n = k < 0 || *n + (u32)k >= size ? size - 1 : *n + (u32)k;
}

bool Screenshot_Wanted(void)
{
    Handle file;
    if (R_FAILED(FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                         fsMakePath(PATH_ASCII, SCREENSHOT_FLAG_PATH), FS_OPEN_READ, 0)))
        return false;
    FSFILE_Close(file);
    return true;
}

void Screenshot_Take(Handle game, void (*tick)(void))
{
    char unreported[4];
    Screenshot_Report(unreported, sizeof(unreported), true);
    memset(&s_shot, 0, sizeof(s_shot));
    s_shot.taken = true;
    Stamp(s_shot.stamp, sizeof(s_shot.stamp), osGetTime());

    // The banner on screen, then what's there.
    tick(), tick();
    LookNow();
    if (s_shot.count == 0)
    {
        s_shot.failed = "no screen to save";
        return;
    }

    // Room for the copies and a piece to write them with (a smaller piece if that's what it takes).
    u32 size = HeldSize();
    for (u32 piece = PIECE_MOST; piece >= PIECE_LEAST && s_shot.held == NULL; piece /= 2)
    {
        s_shot.piece = malloc(piece);
        s_shot.held = s_shot.piece != NULL ? malloc(size) : NULL;
        if (s_shot.held != NULL)
            s_shot.pieceSize = piece;
        else
        {
            free(s_shot.piece);
            s_shot.piece = NULL;
        }
    }
    if (s_shot.held == NULL)
    {
        TakePaused(game, tick);
        return;
    }

    // The bottom screen first: the banner was just put back in what it shows.
    u64 from = osGetTime();
    s_shot.copied = true;
    for (int top = 0; top < 2 && s_shot.failed == NULL; top++)
    {
        bool any = false;
        for (u32 i = 0; i < s_shot.count; i++)
            any |= s_shot.shots[i].top == (bool)top;
        if (any && !CopyScreen(top, tick))
            s_shot.failed = "a screen changed mode while it was copied";
        s_shot.screens += any;
    }
    s_shot.copyMs = (u32)(osGetTime() - from);
    if (s_shot.failed != NULL)
    {
        free(s_shot.held), free(s_shot.piece);
        s_shot.held = s_shot.piece = NULL;
        return;
    }
    // Written on a thread of its own (none: by Screenshot_Report).
    s_shot.writer = threadCreate(WriterMain, NULL, WRITER_STACK, WRITER_PRIORITY, -2, false);
}

bool Screenshot_Report(char *out, u32 size, bool wait)
{
    u32 n = 0;
    out[0] = '\0';
    if (!s_shot.taken)
        return false;
    bool background = s_shot.writer != NULL;
    if (background)
    {
        if (!wait && !s_shot.written)
            return false;
        threadJoin(s_shot.writer, U64_MAX);
        threadFree(s_shot.writer);
        s_shot.writer = NULL;
    }
    else if (s_shot.held != NULL)
    {
        u64 from = osGetTime();
        WriteShots();
        s_shot.writeMs = (u32)(osGetTime() - from);
    }
    free(s_shot.held), free(s_shot.piece);
    s_shot.held = s_shot.piece = NULL;
    s_shot.taken = false;

    // "<stamp>_top.bmp, _bot.bmp saved in /luma/screenshots; copied in 9 ms with the game going on, ..."
    for (u32 i = 0; i < s_shot.saved; i++)
        Add(out, size, &n, "%s_%s.bmp", i == 0 ? s_shot.stamp : ", ", s_shot.shots[i].suffix);
    if (s_shot.saved > 0)
        Add(out, size, &n, " saved in %s", SCREENSHOT_FOLDER);
    if (s_shot.failed != NULL)
        Add(out, size, &n, "%s%s", n > 0 ? "; then " : "", s_shot.failed);
    if (s_shot.failed != NULL && s_shot.result != 0)
        Add(out, size, &n, " (%08lX)", (unsigned long)(u32)s_shot.result);
    if (s_shot.copied && s_shot.wrote)
    {
        Add(out, size, &n, "; copied in %lu ms with the game going on", (unsigned long)s_shot.copyMs);
        if (s_shot.copies > s_shot.screens)
            Add(out, size, &n, " (%lu %s redone after a swap of buffers%s)", (unsigned long)(s_shot.copies - s_shot.screens),
                s_shot.copies - s_shot.screens == 1 ? "copy" : "copies", s_shot.torn ? ", the last with one in it" : "");
        Add(out, size, &n, ", written in %lu ms %s", (unsigned long)s_shot.writeMs,
            background ? "in the background" : "after the banner");
    }
    else if (s_shot.paused)
        Add(out, size, &n, "; not enough memory to hold them: the game paused %lu ms while they were written, %lu KB at a time",
            (unsigned long)s_shot.pausedMs, (unsigned long)(s_shot.pieceSize / 1024));
    return true;
}
