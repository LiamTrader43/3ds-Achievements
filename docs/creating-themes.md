# Creating a theme

A theme decides how the app looks. It's one C file, compiled into a small `.theme` file that goes on the SD card, so you don't need to change or rebuild the app. You'll need to know some C, or be happy to learn by changing code that works.

The app does everything else: the buttons, the touch screen, scrolling, loading, sounds and the words in messages. Your theme only draws. Every theme shows the same things, each in its own way.

- [What you need](#what-you-need)
- [Your first theme](#your-first-theme)
- [Trying it](#trying-it)
- [How a theme works](#how-a-theme-works)
- [What to draw](#what-to-draw)
- [Drawing](#drawing)
- [Things that move](#things-that-move)
- [Home, Library and Store](#home-library-and-store)
- [Taps](#taps)
- [The look in games](#the-look-in-games)
- [What a theme can't use](#what-a-theme-cant-use)
- [App versions](#app-versions)
- [When it doesn't load](#when-it-doesnt-load)
- [Its picture](#its-picture)
- [Sharing it](#sharing-it)
- [Themes to learn from](#themes-to-learn-from)

## What you need

- [devkitPro](https://devkitpro.org/) with the 3DS tools (the `3ds-dev` group: devkitARM and libctru). The app's other libraries aren't needed for a theme.
- A copy of this repository.
- [Azahar](https://azahar-emu.org/), to try the theme on your PC, or a 3DS with 3DS Achievements installed. You'll want the 3DS in the end: only it shows the real speed.
- Python 3 with Pillow, only for making the theme's picture.

## Your first theme

`app/themes/example/` is a starter theme. It draws every screen as plainly as it can, in about 700 lines.

| Home | A game's achievements |
|---|---|
| <img src="../assets/screenshots/theme-example.png" alt="The starter theme's Home: the game's icon and name over its art with bars for achievements and points, and on the bottom screen its latest unlocks and the total for all games" width="400"> | <img src="../assets/screenshots/theme-example-list.png" alt="The starter theme with a game open: its achievements as rows with a picture, name, description and points, the first one selected" width="400"> |

Copy it under a name of your own. In devkitPro's MSYS2 shell:

```bash
cd app
cp -r themes/example themes/mytheme
mv themes/mytheme/theme_example.c themes/mytheme/theme_mytheme.c
sed -i 's/THEME_EXAMPLE/THEME_MYTHEME/g; s/"example"/"mytheme"/g; s/"Example"/"My Theme"/g' themes/mytheme/theme_mytheme.c
make themes/mytheme.theme
```

That gives you `app/themes/mytheme.theme`. Now open `theme_mytheme.c`, change the colours at the top, and run the last line again.

A theme says who it is twice, at the end of the file: in its `Theme`, and in `THEME_MODULE_DEFINE`, which the app reads before it runs any of the theme.

- **id:** 1 to 15 characters of `a`-`z`, `0`-`9`, `-` and `_`. The folder, the `.theme` file and both ids must be the same. Don't use `modern`, `3ds` or the id of a theme in the store: the app puts a bought theme's own file back, so your changes would be gone the next time it opens.
- **name:** up to 31 characters, what the theme list calls it.
- **description:** up to 95 characters, shown under the name.

Build with `make themes/mytheme.theme` rather than plain `make`. Plain `make` builds the whole app and every theme, and copies the store's themes into `achievements/store/` again, where files made by another compiler version show up as changed.

## Trying it

### In Azahar

1. In Azahar, choose **File → Open Azahar Folder** and open the `sdmc` folder. That's the emulator's SD card.
2. Extract the [latest release](https://github.com/LiamTrader43/3ds-Achievements/releases/latest)'s `3ds-achievements.zip` into it, which gives you the app and some games to show.
3. Make the folder `sdmc/achievements/themes` and put `mytheme.theme` in it.
4. Choose **File → Load File...** and open `sdmc/3ds/achievements-viewer.3dsx`.
5. "Couldn't start the tracker" is normal here, because the tracker needs a real console. Press A.
6. Press X for the settings, choose **Theme**, and pick yours.

The app remembers the theme, so after a change you only copy the new file over the old one and load the app again.

Two things are different on a real 3DS. The emulator's speed says nothing about the console's. And Azahar lets a theme write to its own code and constants, which crashes a 3DS.

### On your 3DS

Put the file in `/achievements/themes/` on the SD card, open the app, press X and choose it under **Theme**. `/achievements/theme.log` says which themes the app found and loaded, and why it skipped any.

If a theme crashes the app every time it opens, delete `/achievements/theme.txt` from the SD card. The app then starts with Modern.

**A theme is a program.** It runs inside the app and can do anything the app can do on your 3DS. Only install themes from people you trust, and share your source when you share a theme.

## How a theme works

A theme is a `Theme`: some numbers and a list of functions the app calls. [`app/source/theme.h`](../app/source/theme.h) describes each one in full. The starter's is at the end of its file.

### The numbers

| Field | What it is |
|---|---|
| `font` | `DRAW_FONT_INTER`, or `DRAW_FONT_SYSTEM` for the console's own font |
| `listTop`, `listHeight`, `boxHeight` | The rows on the bottom screen: where they start, how tall the list is, and how far apart rows are. The app scrolls and finds taps with these, so achievements, store items and settings must all be drawn there. |
| `tabWidth`, `tabTop` | The tap areas of the two button prompts: this wide from each side, from this row down |
| `minPositions` | Home has at least this many positions, empty ones included. 1 for no empty ones. |
| `gameList` | `true`: the app opens with a game to choose, and A opens it |
| `pickColumns` | If you show the games in rows, how many across: Up and Down then move a row. 0 otherwise. |
| `fadeTop`, `fadeBottom` | The bottom screen fades in from this gradient, normally your background |

### The functions

| Function | When the app calls it | Needed |
|---|---|---|
| `reset` | When the app starts with this theme, and when the theme is chosen. Forget anything you were moving, and tell the app about [sections](#home-library-and-store), [taps](#taps) and the rest here. | yes |
| `drawLoading` | The first two frames, before the games are read. Both screens are black. | yes |
| `drawTopBackground` | Before the top screen is drawn, once for both eyes. The place for `Draw_Hero`. | |
| `drawTop` | The top screen in Home, once per eye | yes |
| `topCovers` | Before the top screen is drawn: true if you set every pixel of it | yes |
| `topChanged` | Every frame: true if something changed by itself, like a clock, so the top screen is drawn again | |
| `drawBottom` | The bottom screen, whenever something on it changed | yes |
| `drawSettingsTop` | The top screen while the settings are open, once per eye. Without it, the usual top screen stays. | |
| `drawSettingsBottom` | The settings, or one of their lists (themes, sounds) | yes |
| `drawPopup` | A message over the top screen, once per eye, after the rest of it | yes |
| `drawShareTop`, `drawShareBottom` | The share screen (Y). Both screens are black first. | yes |
| `animate` | Every frame, with the milliseconds since the last: true while something still moves | yes |
| `drawIdle` | Every frame in which the top screen isn't redrawn | |

### Every pixel

The app doesn't clear a screen before it asks for it. `drawBottom`, `drawSettingsBottom` and `drawLibraryBottom` must set every pixel of the bottom screen, and so must the top screen's functions, `drawSettingsTop` included, when `topCovers` returns true. If you miss some, those pixels show an old frame and flicker. Start with something that fills the screen: `Draw_Rect` over all of it, `Draw_Gradient`, or `Draw_Hero`.

If `topCovers` returns false, the app makes the top screen black first. That costs time, so return true if you can.

## What to draw

Everything the app knows is in the `g_` variables and the `Ui_` functions of [`app/source/ui.h`](../app/source/ui.h). They're the app's: read them, never change them.

### The bottom screen

`drawBottom(game, scroll, details, loaded)` covers most of the app. Ask in this order:

| If | Show |
|---|---|
| `g_gameCount == 0` | That there are no games |
| `Ui_IsStore(game)` | What the store sells: `g_count` items, each a `Store_Item(i)`, `g_selected` highlighted |
| `Ui_IsAll(game)` | The position at the end of Home that opens the Library |
| `game >= g_gameCount` | Nothing: an empty position |
| `g_picking` | The highlighted game's numbers. No game is open yet. |
| `details` | Achievement `g_selected` in full |
| none of these | The game's achievements, `g_selected` highlighted |

`scroll` is how many pixels the list has moved up. It isn't always a whole row, since the list can be dragged, so the first and last rows can be cut: draw them between `Draw_ClipRows(top, bottom)` and `Draw_ClipRows(0, SCREEN_HEIGHT)`. `loaded` is false for a moment after a game is chosen, until its achievements have been read.

### Games and achievements

| Name | What it is |
|---|---|
| `g_games[i]` | A game: `title`, `icon` (if `hasIcon`), `unlocked` of `total`, `earned` of `points` |
| `g_names[i]`, `g_descriptions[i]`, `g_points[i]`, `g_unlocked[i]` | The open or highlighted game's achievements, `g_count` of them |
| `Ui_AchievementIcon(i, unlocked)` | An achievement's picture, 48x48 |
| `g_missable[i]` | It can be missed for good |
| `g_partsDone[i]`, `g_partsTotal[i]` | An achievement done in parts (a total of 0: it isn't). Its parts are `g_partNames` and `g_partDone` from `g_partFirst[i]` on. In the full view, `Ui_PartsView` (theme API 15) says which of them to draw where. |
| `Ui_Measured(i, full, text, size)` | How far a locked one's number is, like "4,200/5,000". False if there's none. |
| `g_recent[k]` | The latest unlocks, `g_recentCount` of them, newest first |
| `Ui_LastPlayed`, `Ui_PlayTime` | A game's last time and play time as text. The play time is `""` when it isn't known. |
| `Ui_Totals` | All games added up |
| `g_trackerRunning`, `Ui_Battery`, `Update_AppVersion()` | For a status line |

### Prompts, messages and settings

The app has the words ready, so your theme says the right thing even about features added later:

- **Prompts:** `g_tabs[TAB_LEFT]` and `g_tabs[TAB_RIGHT]` say what buttons do now, like "B" and "Back". Draw both in the bottom corners, skip one whose `key` is 0, and show `g_tabPressed` as pressed.
- **Messages:** `Ui_PopupText` gives a title, up to four lines, maybe an error code, a progress bar and the buttons.
- **Settings:** `Ui_MenuTitle()`, `Ui_MenuCount()` lines scrolled by `g_menuScrollPixels` (from theme API 14; before it, from line `g_menuScroll` on), and `Ui_Setting(i, &s)` for each one's name, value and description. The same function shows the lists of themes and sounds.
- **Sharing:** `Share_View` says what state it's in, with the image and the QR code.

## Drawing

[`app/source/draw.h`](../app/source/draw.h) lists every function. The top screen is 400 pixels wide, the bottom one 320, and both are 240 high. `GFX_TOP` and `GFX_BOTTOM` say which one you mean.

| Function | Draws |
|---|---|
| `Draw_Rect`, `Draw_RoundRect`, `Draw_RoundRectGradient`, `Draw_RoundRing` | Boxes and outlines. Rounded corners are smooth. |
| `Draw_Gradient` | Rows of the screen fading from one colour to another |
| `Draw_Text`, `Draw_TextShadow` | A line of text at scale 1 (13 pixels high) or 2 (26). They return its width. |
| `Draw_TextWidth`, `Ui_Ellipsize`, `Ui_DrawWrapped` | Measure text, cut it with "...", wrap it over lines |
| `Draw_IconScaled` | A game's icon at any size from 2 to 128, with rounded corners |
| `Draw_TrophyIcon`, `Draw_TrophyScaled` | An achievement's picture at 48 pixels, or smaller |
| `Draw_Shadow`, `Draw_Darken` | A soft shadow, or part of the screen darker |
| `Draw_Hero` | A picture over the whole top screen, normally the game's art (`g_heroDim`) |
| `Draw_Pixels`, `Draw_Image` | Your own picture. `Draw_Pixels` is much faster, but takes it in the screen's own order: columns from the left, each from the bottom up, blue first. |

Text is one byte per character, in Windows-1252. Accented letters work, and in your own strings you write them as bytes: `"Pok\xe9mon"`.

### 3D

With the 3D slider up, the app draws the top screen twice, once for each eye. `Draw_Depth(n)` sets how far in front of the screen (above 0) or behind it (below 0) the next things appear. The left eye always looks exactly like 2D, so a theme that never calls it is simply flat. The themes stay between -10 and 8.

`Draw_Hero` takes a depth of its own and draws for both eyes, which is why it belongs in `drawTopBackground`.

### Speed

An Old 3DS has to finish a frame in 16.7 milliseconds, and all drawing is done by its processor. Boxes, text and icons are quick enough to redraw a whole screen. Your own loops over many pixels aren't. If you want glass, glows or a detailed background, draw it once into a picture of your own and copy that: the top screen's background in `Draw_Hero`'s format ([`hero.h`](../app/source/hero.h)), pieces with `Draw_Pixels`. Copying the whole top screen takes about 3 milliseconds.

If your top screen doesn't show the game's art, say so in `reset` with `Theme_SetFlags(&THEME_MYTHEME, THEME_FLAG_NO_BACKGROUND)`. The app then doesn't redraw the top screen just to fade the art in.

`make BENCH=1` in `app/` builds a drawing test, `achievements-bench.3dsx`: it plays the same 17 seconds of input in the theme you use, then writes which frames were late to `/achievements/bench.log`.

## Things that move

There are two ways to move something on the top screen:

- **`animate`** returns true while it moves, and the app redraws the whole top screen each frame. Good for a short movement when another game is chosen.
- **`drawIdle`** draws only what moves, in frames where nothing else is redrawn. Good for something that never stops, like a twinkling star.

`drawIdle` needs more care:

- Each screen has two buffers that take turns, so the one you draw in shows what was there two frames ago. Put the background back everywhere your thing was in the last two frames, then draw it in its new place.
- Draw for both eyes yourself: `for (int eye = 0; eye < Draw_Eyes(); eye++) { Draw_Eye(eye); ... }`, then `Draw_Eye(0)`.
- It's also called while the settings are open, but never under a message or on the share screen. Remember what the top screen shows, and draw nothing if your thing isn't on it.

## Home, Library and Store

L and R switch between three sections, and `g_section` says which one shows. Your theme tells the app that it has them by calling `Theme_SetSections` in `reset`, with a `ThemeSections`:

| Field | What it is |
|---|---|
| `libraryColumns`, `libraryRows` | The Library's grid of games |
| `drawLibraryTop(game, heroLevel)` | The top screen in the Library. `game` is an index in `g_games`, or -1 if no game matches. |
| `drawStoreTop(heroLevel)` | The top screen in the Store, for item `g_selected` |
| `drawLibraryBottom()` | The grid: `g_library[i]` are indexes in `g_games`, `g_libraryCount` of them, from row `g_libraryTop` on. With `g_sortOpen`, the sort and filter sheet instead. |
| `libraryAt(x, y)` | What's under the stylus there |

Both top screens must set every pixel together with `drawTopBackground`, whatever `topCovers` says. Home's bottom screen and the Store's are your `drawBottom`.

Home shows the seven games played last (`Ui_HomeGames()`), then a position for all of them (`Ui_IsAll`). Show the names of the sections somewhere on every top screen (`Ui_SectionName`), so people know L and R do something.

A theme that doesn't call `Theme_SetSections` gets the older layout: one row with every game and the store at its end, and no Library.

## Taps

Taps on rows and on the two prompts already work, from the numbers in your `Theme`, and so does dragging lists, the settings included. For the rest, tell the app where things are:

- **The games in Home**, if you draw them on the bottom screen: `Theme_PickTaps(&THEME_MYTHEME, At)` in `reset`. `At(game, x, y)` returns the position at that point, with position `game` highlighted, or -1. The DS theme does this for its grid.
- **The Library:** `libraryAt` in your `ThemeSections`.
- **Anything else you place yourself** (theme API 14): `Theme_SetTaps(&THEME_MYTHEME, &taps)` in `reset`, with a `ThemeTaps`. Each part is optional:
  - `tabAt(x, y)`: which prompt is at that point (`TAB_LEFT`, `TAB_RIGHT` or -1), if yours aren't in the bottom corners. It replaces `tabWidth` and `tabTop`.
  - `sectionAt(x, y)`: the section (`SECTION_HOME`, `SECTION_LIBRARY`, `SECTION_STORE`) a tap there switches to, or -1, if you draw tabs for them on the bottom screen. The app asks only where L and R switch sections.
  - `storeListHeight`: how much of the Store's list shows, if something covers its bottom. The Store's list then scrolls far enough to show its last item above it.

  The Sticker Star theme uses all three: its prompts are along the top, and its section tabs along the bottom.
- **Smooth scrolling in the settings** (theme API 14): draw the settings' lines from `g_menuScrollPixels`, the list's scroll in pixels (`boxHeight` a line), instead of `g_menuScroll`, its first line. While the stylus drags the list, the pixels follow it and `g_menuScroll` is only the nearest line.
- **An achievement's parts in its full view** (theme API 15): work out how many lines of parts fit, then call `Ui_PartsView(i, rows, top, lineHeight, &view)` with achievement `i`, those lines, the first one's `y` and their height. `view` (a `PartsView`) says which to draw: `view.count` parts from `view.first` (add `g_partFirst[i]` for `g_partNames` and `g_partDone`), `view.columns` to a line, left to right then down. When `view.lines` is more than `view.rows` they don't all fit: show which ones are on screen, e.g. "11-20 of 35" at the right of the heading. The app scrolls them with L/R, Left/Right, its "R More parts" prompt and the stylus, and asks you to draw again. A theme that doesn't call it can't scroll them.

## The look in games

The banners and the list you open in a game (R + A + Left) can have your theme's look too. The tracker can't run themes, so the app asks yours to draw a few pieces, like a row, a badge and the banner, and saves them as pictures in `/achievements/overlay.bin` with the places for the text.

Call `Theme_SetOverlay` in `reset` with two functions: one fills in an `OverlayLayout` (where text goes, and its colours), the other draws one piece at a time. The shortest one to copy is in [`theme_3ds.c`](../app/themes/3ds/theme_3ds.c): `OverlayLayout3ds` and `OverlayDraw3ds`. [`overlay_theme.h`](../sysmodule/tracker/source/overlay_theme.h) explains every field.

The app makes the file again when your theme changes and it's opened, and `theme.log` says how that went. You need a 3DS to see the result. Without `Theme_SetOverlay`, as in the starter, games show the tracker's own look.

## What a theme can't use

A theme isn't linked with the app. It gets what's listed in [`app/source/theme_api.h`](../app/source/theme_api.h), and nothing else from the C library or libctru:

- **You have** `snprintf`, `vsnprintf`, `strftime`, `time`, `gmtime`, `osGetTime`, `svcGetSystemTick`, and `memcpy`, `memmove`, `memset`, `memcmp`, `strlen` and `strcmp`.
- **You don't have** `malloc`, files, or maths functions like `sinf` and `sqrtf`. Use static arrays, and tables for angles (the DS theme's clock has one). Using something else stops the build with "undefined reference to ...".
- **Memory:** up to 4 MB, code and arrays together. An array that starts out as zeros takes no room in the file.
- **Include `theme_module.h` after every other header.** It turns the app's names into macros, so you also can't call a variable of your own `time` or `g_games`.
- **Don't write to constants.** They're in the part of memory that holds the code, which can't be changed on a 3DS.

## App versions

The app hands themes a list of functions that grows with new versions, the theme API. A theme is built for the newest one unless you say otherwise, and an older app doesn't load it.

| Theme API | App | Added |
|---|---|---|
| 2 | 2.0.0 | Everything not listed below |
| 3, 4, 5 | 2.1.0 | `g_missable`, the parts (`g_partsDone`...), `Ui_AchievementIcon` |
| 6 | 2.2.0 | `Ui_Measured` |
| 7 | 2.4.0 | `Theme_PickTaps`, `Theme_SetFlags`, `Draw_Pixels` |
| 8 | 2.5.0 | `Theme_SetOverlay` |
| 9 | 2.5.1 | Copies made by the GPU (`Draw_Alloc`, `Draw_CopyStart`...) |
| 10 | 2.6.0 | `Store_Needs` |
| 11, 12 | 2.7.0 | `Theme_SetSections` and the Library, `Ui_DrawStorePreview`, `Ui_DrawThemePreview` |
| 13 | 2.8.0 | `Ui_PlayTime` |
| 14 | 2.9.0 | `Theme_SetTaps`, `g_menuScrollPixels` |
| 15 | the next release | `Ui_PartsView` |

To support older apps, say which version you build for before including `theme_module.h`. Anything newer then doesn't compile by its plain name, and you ask for it while running:

```c
#define THEME_MODULE_API 11         // app 2.7.0 and newer
#include "theme_module.h"

static bool HasPlayTime(void)
{
    return theme_api->version >= 13 && theme_api->size >= THEME_API_SIZE_13;
}

// ...
if (HasPlayTime())
    theme_api->Ui_PlayTime(game, text, sizeof(text));
```

A theme built this way keeps working in newer apps. If something it uses ever has to change, themes will need to be built again, and the app says "made for an older version of the app". That hasn't happened since 2.0.0.

## When it doesn't load

If the chosen theme can't be loaded, the app says so and uses Modern. `/achievements/theme.log` has the reason:

| It says | What to do |
|---|---|
| its theme is X (the file should be X.theme) | Give the file the id in `THEME_MODULE_DEFINE` |
| there's already a theme X | Use another id |
| made for a newer version of the app | Update the app, or build for an older theme API |
| made for an older version of the app | Build the theme again with the current source |
| its id doesn't match its file | Use the same id in the `Theme` and in `THEME_MODULE_DEFINE` |
| something is missing from it | A function marked "yes" in the table above isn't set |
| its layout doesn't make sense | `boxHeight` and `listHeight` must be above 0, `minPositions` at least 1 |
| not enough memory | Use smaller arrays |
| damaged file, the file is cut short, not a theme file | Copy it to the SD card again |
| too many themes | The app lists 16, with the two that come with it |

## Its picture

The theme list shows a picture of each theme: its top screen in Home. Take a screenshot with your theme on, in Azahar with **Tools → Capture Screenshot** (at the original size, 400x480), or on the 3DS from Luma's Rosalina menu, which saves `..._top.bmp` in `/luma/screenshots`. Then, in the repository's folder:

```bash
python tools/store_preview.py screenshot.png mytheme .
```

Put the `mytheme.png` it makes next to `mytheme.theme` on the SD card.

## Sharing it

Give people the `.theme` file and its picture to put in `/achievements/themes/`, and your source with them. This repository is GPLv3, so a theme based on its code has to come with its source under the same license.

To suggest your theme for the app's store, open a pull request to `main` with:

- your folder in `app/themes/`;
- its picture, `achievements/store/<id>.png`;
- a line for it in `achievements/store/items.txt`, whose comments explain the format.

Leave out the compiled `.theme`: it gets built from your source, so everyone can be sure the two match. Say in the pull request whether you tried it on a real 3DS, and on which one.

Draw everything yourself. A theme can be in the spirit of something you like, but it can't have anyone else's logos, pictures or fonts in it.

## Themes to learn from

| Theme | Good for |
|---|---|
| [Example](../app/themes/example/theme_example.c) | Starting. Every screen, nothing fancy. |
| [Modern](../app/source/theme_modern.c) | Tiles that grow and slide (`animate`), a light running around a frame (`drawIdle`). It's part of the app, so it uses a few things that aren't in the theme API. |
| [3DS](../app/themes/3ds/theme_3ds.c) | The system font, buttons and badges, the shortest look in games |
| [DS](../app/themes/ds/theme_ds.c) | Games as a grid you can tap, a clock drawn without maths functions, one file that works from app 2.0.0 on |
| [GameCube](../app/themes/gamecube/theme_gamecube.c) | Glass and glows drawn into pictures of its own, a cube that turns in `drawIdle` |
| [Star Chart](../app/themes/starchart/theme_starchart.c) | A background made once and kept, small things moving over it, a figure made from each game's ID |
