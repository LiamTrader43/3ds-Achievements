#ifndef UI_H
#define UI_H

// What the app shows, shared by main.c, which changes it, and the themes (theme_*.c), which
// draw it. Every theme shows the same things with the same controls; only the drawing differs.

#include <3ds.h>
#include <stdint.h>

#include "draw.h"
#include "games.h"
#include "hero.h"
#include "parts_view.h"
#include "rewards.h"
#include "store.h"

#define MAX_ACHIEVEMENTS    256     // the tracker's MAX_LINES

// The games found.
extern Game         g_games[MAX_GAMES];
extern int          g_gameCount;

// A game is being chosen: none is open yet, so the bottom screen shows the highlighted game's
// stats instead of its achievements (themes with Theme.gameList).
extern bool         g_picking;

// The selected game's achievements, once loaded (g_count is 0 until then).
extern const char  *g_names[MAX_ACHIEVEMENTS];
extern const char  *g_descriptions[MAX_ACHIEVEMENTS];
extern uint16_t     g_points[MAX_ACHIEVEMENTS];
extern bool         g_unlocked[MAX_ACHIEVEMENTS];
extern bool         g_missable[MAX_ACHIEVEMENTS];   // can be missed for good ("@missable" lines)
// Achievements done in parts ("@parts"): parts done and in total (0 and 0: not done in parts), and
// each one's parts: g_partNames/g_partDone from g_partFirst[i], g_partsTotal[i] of them.
extern uint8_t      g_partsDone[MAX_ACHIEVEMENTS];
extern uint8_t      g_partsTotal[MAX_ACHIEVEMENTS];
extern uint16_t     g_partFirst[MAX_ACHIEVEMENTS];
extern const char  *g_partNames[MAX_ACHIEVEMENTS];
extern bool         g_partDone[MAX_ACHIEVEMENTS];
// Achievement i's parts in a full view with rows lines of room, each lineHeight pixels, the first at
// y = top (theme API 15): which to draw, and where (parts_view.h: one column or two, left to right
// then down). When they don't all fit, the app scrolls them by whole lines (main.c: L/R, Left/Right,
// a drag); this keeps where, and what was shown for the buttons and the stylus.
void        Ui_PartsView(int i, int rows, int top, int lineHeight, PartsView *v);
extern int  g_partsScroll;                  // the first line of parts shown (main.c; clamped by Ui_PartsView)
// What Ui_PartsView last laid out for achievement i: false if it hasn't been drawn since
// Ui_PartsForget (a theme that doesn't call it can't scroll its parts).
typedef struct
{
    int rows, lines, top, lineHeight;
} UiPartsShown;
bool        Ui_PartsShown(int i, UiPartsShown *shown);
void        Ui_PartsForget(void);           // another achievement opened: back to its first parts
// Measured progress (a number the game keeps, from the tracker's measured.txt): the latest value
// (0 = none known), the target (0 = not measured), shown as a percentage. Themes use Ui_Measured.
extern uint32_t     g_measured[MAX_ACHIEVEMENTS];
extern uint32_t     g_measuredTarget[MAX_ACHIEVEMENTS];
extern bool         g_measuredPercent[MAX_ACHIEVEMENTS];
extern int          g_count;
extern int          g_selected;             // the achievement Up/Down have selected
extern u16          g_gameUnlocked[ICON_SIZE * ICON_SIZE], g_gameLocked[ICON_SIZE * ICON_SIZE];
extern bool         g_hasGameIcons;         // this game has its own achievement icons
extern GameIcons    g_icons;                // and maybe a picture for each achievement (icons.bin)

// Its most recently unlocked achievements, newest first: indices into g_names.
#define RECENT_MAX  3
extern int          g_recent[RECENT_MAX];
extern int          g_recentCount;

// The selected game's background (hero.bin), and as the top screen shows it (Draw_DimHero).
extern u8           g_hero[HERO_BYTES];
extern u8           g_heroDim[HERO_BYTES];
extern bool         g_heroReady;

// The store: a position in the row after the games (Ui_IsStore), selling things for the
// system's Play Coins (store.c, rewards.c).
extern Game         g_storeTile;            // its tile in the row: the store's bag, "Store"
extern int          g_coins;                // the Play Coins there are (-1: couldn't be read)
extern Rewards      g_rewards;              // the Play Coins given when the app opened
extern int          g_buyItem;              // the item the buying popups are about
extern int          g_paidOwed;             // coins kept from before, added after a purchase

// The settings the hints show.
extern bool         g_trackerRunning;
extern bool         g_patchedAllowed;
extern bool         g_autostart;            // "Start with the console" (autostart.c)
extern bool         g_autostartUsable;      // Luma's options for it are on

// The message over the top screen, if any.
typedef enum
{
    POPUP_NONE, POPUP_START_FAILED, POPUP_STOP_FAILED,
    POPUP_UPDATE, POPUP_DOWNLOADING, POPUP_UPDATE_FAILED,
    POPUP_APP_UPDATE, POPUP_APP_DOWNLOADING, POPUP_APP_UPDATED, POPUP_APP_FAILED,
    POPUP_THEME_FAILED,             // an add-on theme couldn't be loaded (Theme_Error)
    POPUP_COINS,                    // Play Coins earned (g_rewards)
    POPUP_BUY, POPUP_BOUGHT, POPUP_NOT_ENOUGH, POPUP_BUY_FAILED,    // the store (g_buyItem)
    POPUP_AUTOSTART_ON,             // "Start with the console" turned on
    POPUP_AUTOSTART_FAILED,         // couldn't turn it on or off (g_popupResult, autostart.h)
    POPUP_AUTOSTART_OFF,            // it was turned off since the app was last open (why: g_popupResult)
    POPUP_AUTOSTART_CONFIRM,        // before turning it on: what game patching also does (A turns it on)
    POPUP_HOTKEY,                   // choosing the in-game list's buttons: hold them (g_hotkeyHeld, g_hotkeyProgress)
    POPUP_HOTKEY_SET,               // they're saved (g_hotkey)
    POPUP_HOTKEY_FAILED,            // they couldn't be saved
    POPUP_HOTKEY_WARN,              // they could get in the way while playing (g_hotkeyChosen): A uses them anyway
    POPUP_STORE_LOCKED,             // the store item g_buyItem is locked: what unlocks it (Store_Lock)
    POPUP_CHECKING,                 // the settings' Check for updates: looking on GitHub (B closes it, the check goes on)
    POPUP_UP_TO_DATE,               // it found nothing newer
    POPUP_CHECK_FAILED              // it couldn't reach GitHub (g_popupResult, g_updateStatus); A tries again
} Popup;

extern Popup        g_popup;
extern Result       g_popupResult;
extern int          g_newGames, g_updatedGames;
extern int          g_storeFiles;           // the store's files to download (POPUP_UPDATE)
extern int          g_downloadDone, g_downloadTotal;
extern const char  *g_appVersion;           // a newer release of the app, or NULL
extern bool         g_appChanged;           // a failed app update still replaced something
extern bool         g_trackerNotRestarted;  // the tracker was updated but couldn't be restarted
extern bool         g_canRestart;           // after an app update: the new version starts by itself

// What the popup says, for a theme to lay out. Short notices have a few centred lines;
// problems have the error code, then lines explaining it.
#define POPUP_LINES 4
typedef struct
{
    const char *title;
    bool        problem;                    // something failed
    bool        centred;                    // the lines are short notices (else left-aligned, after the code)
    bool        emphasizeFirst;             // the first line matters most
    int         lineCount;
    const char *lines[POPUP_LINES];
    bool        showCode;                   // "Error 0x..." before the lines
    Result      code;
    bool        progress;                   // a bar: done of total
    int         done, total;
    const char *buttonA, *buttonB;          // what A and B do, or NULL (no button)
    char        titleText[48], lineText[64], lineText2[64];    // room for the title and lines when made up
} PopupText;

void    Ui_PopupText(PopupText *t);

// The row's positions: the games, any empty ones (up to the theme's Theme.minPositions), then
// the store, last (there's no row, and no store, without games).
int     Ui_StorePosition(void);
int     Ui_RowPositions(void);
bool    Ui_IsStore(int position);

// Sets up the store's tile and reads what's been bought (once, when the app opens).
void    Ui_StoreInit(void);

// Item i's icon (48x48 like a trophy): its own, a corner of its theme's picture (preview.h), or
// the store's bag.
const u16 *Ui_StoreIcon(int i);

// A picture of what a theme looks like (its top screen, preview.h), made smaller to w x h (at most
// 400 x 240) at (x, y): store item i's theme, or theme i of the settings' theme list (MENU_THEMES:
// Theme_Info's order). False, with nothing drawn, if there's none (not a theme, no picture yet).
bool    Ui_DrawStorePreview(gfxScreen_t screen, int i, int x, int y, int w, int h);
bool    Ui_DrawThemePreview(gfxScreen_t screen, int i, int x, int y, int w, int h);

// The store's background (hero.h's format), for themes that show one: a warm glow behind the
// row, fading into the dark.
void    Ui_StoreBackground(u8 *pixels);

// ---- Sections (theme API 11): Home, Library and Store, switched with L and R while no game is
// open, for a theme that shows them (Theme_SetSections). Without one, the row of games ends in the
// store as before.
enum { SECTION_HOME, SECTION_LIBRARY, SECTION_STORE, SECTION_COUNT };
extern int          g_section;
bool        Ui_Sections(void);                      // the theme in use shows them
const char *Ui_SectionName(int section);            // "Home", "Library", "Store"

// When each game (g_games) was last played (played.h: seconds since 1970 by the 3DS's clock; 0:
// not known). g_games is sorted by it, most recent first (library.c).
extern u64          g_lastPlayed[MAX_GAMES];
// As a theme shows it: "Today", "Yesterday", "3 days ago", "Mar 4", "Mar 4, 2025", or "Not yet".
void        Ui_LastPlayed(int game, char *out, size_t size);

// How long each game (g_games) has been played, in minutes, from the 3DS's play log (playtime.h;
// its releases added up), in g_games' order; PLAY_MINUTES_UNKNOWN when the log couldn't be read.
// Its last time in front counts for g_lastPlayed too.
#define PLAY_MINUTES_UNKNOWN    0xFFFFFFFFu
extern u32          g_playMinutes[MAX_GAMES];
// As a theme shows it (theme API 13): "12 h 30 min", "3 h", "45 min", "Under a minute", "None
// yet"; "" when it isn't known (a theme leaves the line out).
void        Ui_PlayTime(int game, char *out, size_t size);

// Home: the HOME_GAMES most recently played games (positions 0.. Ui_HomeGames() - 1, the same as
// their index in g_games), then a position for every game, which opens the Library: at the
// theme's Theme.minPositions - 1 at least (empty positions before it). The store isn't in the
// row: Ui_StorePosition() is past it, the position the Store section shows.
#define HOME_GAMES  7
int         Ui_HomeGames(void);
int         Ui_AllPosition(void);
bool        Ui_IsAll(int position);

// The Library: every game, sorted, filtered and searched. g_library[0..g_libraryCount) are
// indices into g_games, g_librarySelected the one highlighted (an index into g_library), and
// g_libraryTop the first row shown (of the theme's ThemeSections.libraryColumns across).
enum { SORT_RECENT, SORT_NAME, SORT_MOST_DONE, SORT_LEAST_DONE, SORT_POINTS, SORT_COUNT };
enum { SHOW_ALL, SHOW_IN_PROGRESS, SHOW_NOT_STARTED, SHOW_COMPLETE, SHOW_COUNT };
extern int          g_library[MAX_GAMES];
extern int          g_libraryCount;
extern int          g_librarySelected;
extern int          g_libraryTop;
extern int          g_librarySort, g_libraryShow;
extern char         g_libraryQuery[32];             // what was searched for ("": nothing)
const char *Ui_SortName(int sort);                  // "Recently played"...
const char *Ui_ShowName(int show);                  // "All games"...
// The sort and filter sheet (SELECT) is open, and the line highlighted: SORT_* in its first
// column, SORT_COUNT + SHOW_* in the second.
extern bool         g_sortOpen;
extern int          g_sortCursor;

// (main.c) g_lastPlayed and g_playMinutes read and g_games sorted (after Games_Scan; PlayTime_Update
// first, once); the Library's list made
// again (after a change to the games, the sort, the filter or the search); the search set from
// the keyboard's text (UTF-8).
void        Library_SortGames(void);
void        Library_Update(void);
void        Library_SetQuery(const char *utf8);

// The achievement trophy to draw: the game's own icons if it has them.
const u16 *Ui_Trophy(bool unlocked);

// Achievement i's picture (48x48 like a trophy): its own from the game's icons.bin, else the
// trophy (Ui_Trophy).
const u16 *Ui_AchievementIcon(int i, bool unlocked);

// Achievement i's measured progress as text, while it's locked and a value is known: "4,200/5,000"
// for a list (full: "4,200 of 5,000"), or "84%". False, and out untouched, otherwise.
bool    Ui_Measured(int i, bool full, char *out, size_t size);

// Copies text cut to maxWidth pixels at the given text scale, ending in "..." if it was longer.
void    Ui_EllipsizeScaled(char *out, size_t capacity, const char *text, int maxWidth, int scale);
void    Ui_Ellipsize(char *out, size_t capacity, const char *text, int maxWidth);

// Draws text word-wrapped to width pixels at the given text scale, at most maxLines lines
// (the last one ends in "..." if the text goes on). Returns the y below the last line.
int     Ui_DrawWrappedScaled(gfxScreen_t screen, int x, int y, int width, int lineHeight, int scale,
                             Color color, const char *text, int maxLines);
int     Ui_DrawWrapped(gfxScreen_t screen, int x, int y, int width, int lineHeight, Color color,
                       const char *text, int maxLines);

// Every game's achievements added up.
typedef struct
{
    int unlocked, total;            // achievements
    int earned, points;
    int complete;                   // games with every achievement unlocked
} UiTotals;

void    Ui_Totals(UiTotals *t);

// The settings menu (X): each line's name, its value now, and what it does. Theme opens a list
// of the themes (MENU_THEMES), drawn like the settings: g_menu says which list is showing,
// g_menuScroll its first line shown.
enum { SETTING_TRACKER, SETTING_AUTOSTART, SETTING_PATCHED, SETTING_HOTKEY, SETTING_SCREENSHOTS, SETTING_THEME, SETTING_SOUNDS,
       SETTING_UPDATES, SETTING_COUNT };
// What the last update check found (main.c), for the Check for updates line: a newer app
// (g_appVersion), games or store files to download, GitHub not reached (g_popupResult's code then,
// g_updateStatus GitHub's answer), or nothing. UPDATES_UNKNOWN: the network couldn't be set up.
enum { UPDATES_UNKNOWN, UPDATES_CHECKING, UPDATES_CURRENT, UPDATES_APP, UPDATES_FILES, UPDATES_FAILED };
extern int          g_updates;
extern u32          g_updateStatus;
extern bool         g_screenshots;          // the tracker saves a screenshot at each unlock (Tracker_Screenshots)
extern u32          g_hotkey;               // the buttons that open the in-game list (hotkey.h)
extern u32          g_hotkeyHeld;           // POPUP_HOTKEY: the buttons held now
extern int          g_hotkeyProgress;       // POPUP_HOTKEY: how long they've been held, 0..HOTKEY_HOLD_MS
extern bool         g_hotkeyRosalina;       // POPUP_HOTKEY: the buttons held overlap Rosalina's menu (can't be chosen)
extern u32          g_hotkeyChosen;         // POPUP_HOTKEY_WARN: the buttons held long enough
extern u32          g_rosalina[2];          // Luma's Rosalina menu's combinations (Tracker_RosalinaCombos)
extern int          g_rosalinaCount;
#define HOTKEY_HOLD_MS 1500                 // held this long, they become the hotkey

// Whether keys overlap a combination of Rosalina's menu (hotkey.h Hotkey_Overlaps).
bool    Ui_HotkeyRosalina(u32 keys);
enum { MENU_SETTINGS, MENU_THEMES, MENU_SOUNDS };     // MENU_SOUNDS: the sound sets, then Off
extern int          g_menu;
extern int          g_menuScroll;
// The same in pixels (Theme.boxHeight a line): g_menuScroll lines, or in between while the stylus drags
// the list (then g_menuScroll is the nearest line). Theme API 14: a theme can draw from it to scroll smoothly.
extern int          g_menuScrollPixels;
// While the settings are open (main.c sets these before drawing), the line highlighted: for a theme
// that shows its usual top screen then (Theme.drawSettingsTop NULL) and draws the theme list's
// picture on it (Modern). Not in theme_api.h: add-ons have their own drawSettingsTop.
extern bool         g_settingsOpen;
extern int          g_settingsItem;
typedef struct
{
    const char *name, *value, *description;
    bool        on;                 // the value is "on" (or a choice, like the theme)
} UiSetting;

void    Ui_Setting(int i, UiSetting *s);       // line i of the list showing (g_menu)
int     Ui_MenuCount(void);                    // its lines
const char *Ui_MenuTitle(void);               // "Settings" or "Theme"

// The button prompts in the bottom screen's corners: a button's name and what it does there
// (key 0: none). main.c says which are shown; every theme shows them in the bottom-left and
// bottom-right corners, each its own way. A tap on one (the theme's Theme.tabWidth x tabTop
// area) presses its button.
enum { TAB_LEFT, TAB_RIGHT };
typedef struct
{
    u32         key;                // KEY_A, KEY_B...
    const char *button, *label;     // "B", "Back"
} UiTab;
extern UiTab        g_tabs[2];
extern int          g_tabPressed;   // the prompt a finger is on, or -1

// Moves value toward target by at most step.
int     Ui_Approach(int value, int target, int step);

// The battery's level, 0-5 (-1 if it can't be read), read at most every 10 s; charging: it's
// charging (or NULL).
int     Ui_Battery(bool *charging);

#endif
