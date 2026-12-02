#include "look.h"

#include <stdlib.h>
#include <string.h>

// Reads [offset, offset + bytes) of the open file into to. False unless all of it was read.
static bool ReadAt(Handle file, u64 offset, void *to, u32 bytes)
{
    u32 read = 0;
    return R_SUCCEEDED(FSFILE_Read(file, &read, offset, to, bytes)) && read == bytes;
}

bool Look_Load(Look *look, bool menu, const char **why)
{
    static const char *const NO_FILE = "no file (the tracker's own look)", *const BAD = "damaged or of another version",
                             *const NO_MEMORY = "not enough memory", *const UNREADABLE = "couldn't be read";
    memset(look, 0, sizeof(*look));
    *why = NO_FILE;

    Handle file = 0;
    if (R_FAILED(FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                         fsMakePath(PATH_ASCII, OVERLAY_THEME_FILE), FS_OPEN_READ, 0)))
        return false;

    OverlayThemeHeader h;
    u64 size = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &size)) && ReadAt(file, 0, &h, sizeof(h));
    *why = ok ? BAD : UNREADABLE;
    const OvPackPlace *place = menu ? &h.menu : &h.banner;
    ok = ok && size <= OVERLAY_THEME_MOST && h.magic == OVERLAY_THEME_MAGIC && h.format == OVERLAY_THEME_FORMAT &&
         h.layoutSize == sizeof(OverlayLayout) && sizeof(h) + sizeof(OverlayLayout) <= size &&
         place->offset % 4 == 0 && place->offset <= size && place->size <= size - place->offset;

    // The layout, then the pack (4-byte aligned) in one block.
    const u32 packAt = (sizeof(OverlayLayout) + 7) & ~7u;
    if (ok)
    {
        look->memory = malloc(packAt + place->size);
        *why = NO_MEMORY;
        ok = look->memory != NULL;
    }
    if (ok)
    {
        *why = UNREADABLE;
        ok = ReadAt(file, sizeof(h), look->memory, sizeof(OverlayLayout)) &&
             ReadAt(file, place->offset, (u8 *)look->memory + packAt, place->size);
    }
    FSFILE_Close(file);
    if (ok)
    {
        *why = BAD;
        look->layout = look->memory;
        ok = OvLayout_Check(look->layout) && OvPack_Read(&look->pack, (u8 *)look->memory + packAt, place->size);
    }
    if (!ok)
    {
        Look_Free(look);
        return false;
    }
    *why = NULL;
    return true;
}

void Look_Free(Look *look)
{
    free(look->memory);
    memset(look, 0, sizeof(*look));
}
