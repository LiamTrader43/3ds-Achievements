"""Makes a theme's picture for the store and the settings' theme list (app/source/preview.h).

    python tools/store_preview.py <screenshot> <theme id> [<out dir>]

The screenshot is the theme's top screen: a 400x240 image (Rosalina's top screen screenshot from
the 3DS, its /luma/screenshots/top_*.bmp, or any PNG), or a 400x480 one with the top screen over
the bottom one (only its top half is used). Another size is cropped to 5:3 from its middle and made
400x240. Writes <out dir>/<theme id>.png (default: achievements/store, beside the theme's file
there), 8-bit RGB, as small as Pillow makes it; "make store" in app/ checks it and copies it for the
release zip. A theme that comes with the app has its picture in app/data/preview_<id>.png instead.

Needs Pillow (pip install pillow).
"""
import os
import re
import sys

from PIL import Image

WIDTH, HEIGHT = 400, 240
MOST = 256 * 1024           # the app's updater takes store files up to this size


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    source, theme = sys.argv[1], sys.argv[2]
    out = sys.argv[3] if len(sys.argv) == 4 else os.path.join(os.path.dirname(__file__), "..", "achievements", "store")
    if not re.fullmatch(r"[a-z0-9_-]{1,15}", theme):
        sys.exit("the theme id is 1-15 of a-z 0-9 _ -")

    image = Image.open(source).convert("RGB")
    if image.size == (WIDTH, 2 * HEIGHT):
        image = image.crop((0, 0, WIDTH, HEIGHT))       # the top screen over the bottom one
    elif image.size != (WIDTH, HEIGHT):
        w, h = image.size
        if w * HEIGHT > h * WIDTH:                      # wider than 5:3: keep the middle
            cw = h * WIDTH // HEIGHT
            image = image.crop(((w - cw) // 2, 0, (w - cw) // 2 + cw, h))
        else:
            ch = w * HEIGHT // WIDTH
            image = image.crop((0, (h - ch) // 2, w, (h - ch) // 2 + ch))
        image = image.resize((WIDTH, HEIGHT), Image.LANCZOS)

    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, theme + ".png")
    image.save(path, "PNG", optimize=True)
    size = os.path.getsize(path)
    if size > MOST:
        os.remove(path)
        sys.exit("%s came out %d bytes, over the %d the app's updater takes" % (path, size, MOST))
    print("%s: %d bytes" % (path, size))


if __name__ == "__main__":
    main()
