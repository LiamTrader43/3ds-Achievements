"""Checks the store's list and puts the themes it sells beside it (app/source/store.h).

    python3 tools/store_build.py <items.txt> <themes dir> <out dir> [<copy dir>]

"make store" in app/ runs it: items.txt is the repository's achievements/store/items.txt, the out
dir achievements/store/ (the app downloads new and changed files from there, like games' files)
and the copy dir sysmodule/dist/achievements/store/ (for the release zip). For each theme item it
copies <themes dir>/<theme>.theme to <theme>.theme in the out dir and the copy dir, its picture
<theme>.png (made in the out dir by tools/store_preview.py; optional) to the copy dir, and the list
to the copy dir, each only if it changed.

items.txt, a line per item ('#' starts a comment):

    <ID> <price> <kind> <value> [<unlock>] <name> | <description>
    THEME_DS 100 theme ds DS theme | The app in the style of the original DS menu.
    THEME_GOLD 0 theme gold complete:0004000000030800 Gold theme | For finishing Mario Kart 7.

ID: 1-31 of A-Z a-z 0-9 _ -, saved in each buyer's purchases.txt, so never change it once the
item is sold. price: Play Coins, 0-300. kind: theme (value: the theme's id, a themes/<id>/ add-on
in app/). unlock (optional): what unlocks the item, which until then is shown locked and can't be
bought: complete:<TitleID> (that game with every achievement unlocked; the game's folder in
achievements/games), complete:<number> (that many games, 1-99) or complete:any (one game). name:
up to 47 characters, description up to 191, plain ASCII. The app checks the same rules and leaves
out lines it can't use, so a newer kind of item doesn't show in older apps.
"""
import os
import re
import struct
import sys

LIST_NAME = "items.txt"
ID = re.compile(r"[A-Za-z0-9_-]{1,31}")
THEME = re.compile(r"[a-z0-9_-]{1,15}")
THEME_MAGIC = 0x48543341        # "A3TH" (app/source/theme_api.h)
KINDS = ("theme",)
UNLOCK = re.compile(r"complete:(?:any|[0-9]{1,2}|[0-9A-Fa-f]{16})")


def read_list(path, games=None):
    """The items in items.txt, as (line number, ID, price, kind, value, name, description, unlock),
    and the list with plain line ends. games: the games' folders, to check complete:<TitleID>."""
    items, problems, ids = [], [], set()
    # Plain line ends, as git stores it (a Windows checkout may have others), so the copy for the
    # release zip is the same bytes the app downloads from the repository.
    raw = open(path, "rb").read().replace(b"\r\n", b"\n")
    for number, line in enumerate(raw.split(b"\n"), 1):
        try:
            text = line.decode("ascii").strip()
        except UnicodeDecodeError:
            problems.append("line %d: only plain ASCII" % number)
            continue
        if not text or text.startswith("#"):
            continue
        if any(ord(c) < 32 and c != "\t" for c in text):
            problems.append("line %d: a control character" % number)
            continue
        parts = text.split(None, 4)
        if len(parts) < 5:
            problems.append("line %d: needs <ID> <price> <kind> <value> <name>" % number)
            continue
        item_id, price, kind, value, rest = parts
        unlock = None
        first = rest.split(None, 1)
        if ":" in first[0]:
            unlock = first[0]
            rest = first[1] if len(first) > 1 else ""
            if not UNLOCK.fullmatch(unlock) or int(unlock[9:].replace("any", "1"), 16) == 0:
                problems.append("line %d: %r isn't complete:<TitleID>, complete:<1-99> or complete:any" % (number, unlock))
            elif len(unlock) == len("complete:") + 16 and games is not None:
                folder = os.path.join(games, unlock[9:].upper())
                if not os.path.isfile(os.path.join(folder, "definitions.txt")):
                    problems.append("line %d: no game %s in %s (its folder's title ID, with a definitions.txt)"
                                    % (number, unlock[9:].upper(), games))
        name, _, description = rest.partition("|")
        name, description = name.strip(), description.strip()
        if not ID.fullmatch(item_id):
            problems.append("line %d: ID %r isn't 1-31 of A-Z a-z 0-9 _ -" % (number, item_id))
        elif item_id in ids:
            problems.append("line %d: ID %s is already in the list" % (number, item_id))
        if not price.isdigit() or int(price) > 300:
            problems.append("line %d: price %r isn't 0-300" % (number, price))
        if kind not in KINDS:
            problems.append("line %d: kind %r isn't one of %s" % (number, kind, ", ".join(KINDS)))
        elif kind == "theme" and not THEME.fullmatch(value):
            problems.append("line %d: theme %r isn't 1-15 of a-z 0-9 _ -" % (number, value))
        if not name or len(name) > 47:
            problems.append("line %d: the name is 1-47 characters" % number)
        if len(description) > 191:
            problems.append("line %d: the description is up to 191 characters" % number)
        ids.add(item_id)
        items.append((number, item_id, price, kind, value, name, description, unlock))
    if problems:
        sys.exit("%s:\n  %s" % (path, "\n  ".join(problems)))
    return items, raw


def theme_file(themes, theme):
    path = os.path.join(themes, theme + ".theme")
    try:
        data = open(path, "rb").read()
    except FileNotFoundError:
        sys.exit("%s isn't built (a themes/%s/ add-on in app/)" % (path, theme))
    # ThemeHeader: magic, format, then 7 words; ThemeInfo: magic[8], apiVersion, id[16].
    if len(data) < 36 + 28 or struct.unpack_from("<I", data, 0)[0] != THEME_MAGIC:
        sys.exit("%s isn't a .theme file" % path)
    theme_id = data[36 + 12:36 + 28].split(b"\0")[0].decode("ascii", "replace")
    if theme_id != theme:
        sys.exit("%s is theme %r, not %r" % (path, theme_id, theme))
    if len(data) > 256 * 1024:
        sys.exit("%s is over 256 KB: the app's updater won't download it" % path)
    return data


def preview_file(out, theme):
    """The theme's picture in the store (app/source/preview.h): a PREVIEW_W x PREVIEW_H 8-bit RGB or
    RGBA PNG, not interlaced, up to 256 KB. None if there's none."""
    path = os.path.join(out, theme + ".png")
    try:
        data = open(path, "rb").read()
    except FileNotFoundError:
        print("note: %s has no picture (tools/store_preview.py makes one): the store shows its bag" % theme)
        return None
    if len(data) < 33 or data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        sys.exit("%s isn't a PNG" % path)
    width, height, depth, kind, _, _, interlace = struct.unpack_from(">IIBBBBB", data, 16)
    if (width, height) != (400, 240) or depth != 8 or kind not in (2, 6) or interlace != 0:
        sys.exit("%s must be a 400x240 8-bit RGB PNG, not interlaced (tools/store_preview.py)" % path)
    if len(data) > 256 * 1024:
        sys.exit("%s is over 256 KB: the app's updater won't download it" % path)
    return data


def write_if_changed(path, data):
    """Writes data to path unless it already holds exactly that. True if it wrote."""
    try:
        if open(path, "rb").read() == data:
            return False
    except FileNotFoundError:
        pass
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    open(path, "wb").write(data)
    return True


def main():
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    list_path, themes, out = sys.argv[1:4]
    copy = sys.argv[4] if len(sys.argv) == 5 else None
    # The games are the store folder's neighbour (achievements/games).
    games = os.path.join(os.path.dirname(os.path.abspath(list_path)), "..", "games")
    items, raw = read_list(list_path, games if os.path.isdir(games) else None)

    files = {}
    for _, _, _, kind, value, _, _, _ in items:
        if kind == "theme":
            files[value + ".theme"] = theme_file(themes, value)
            picture = preview_file(out, value)
            if picture is not None:
                files[value + ".png"] = picture
    for name, data in files.items():
        path = os.path.join(out, name)
        written = write_if_changed(path, data)
        copied = copy is not None and write_if_changed(os.path.join(copy, name), data)
        print("%s: %d bytes%s%s" % (path, len(data), "" if written else ", unchanged", ", copied" if copied else ""))
    if copy is not None:
        copied = write_if_changed(os.path.join(copy, LIST_NAME), raw)
        print("%s: %d bytes%s" % (os.path.join(copy, LIST_NAME), len(raw), ", copied" if copied else ", unchanged"))

    for folder in [out] + ([copy] if copy else []):
        for leftover in sorted(os.listdir(folder)):
            if leftover != LIST_NAME and leftover not in files:
                print("note: %s isn't for sale (delete it if it shouldn't be there)" % os.path.join(folder, leftover))
    print("store: %d item%s" % (len(items), "" if len(items) == 1 else "s"))


if __name__ == "__main__":
    main()
