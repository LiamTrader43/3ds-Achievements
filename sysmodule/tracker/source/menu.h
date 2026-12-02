#ifndef MENU_H
#define MENU_H

#include <3ds.h>

// Whether the menu hotkey (R + A + Left, or the app's choice) is held.
bool    Menu_HotkeyHeld(void);

// The buttons that open the menu (hotkey.h); an invalid choice keeps R + A + Left.
void    Menu_SetHotkey(u32 keys);

// Luma's Rosalina menu's combination (0 = none): while all of it is held, the menu doesn't open.
void    Menu_SetRosalina(u32 combo);

// Whether the game is in front, not suspended behind the HOME Menu (from
// APT). Unknown counts as yes. `active` gets APT's active applet ID (0 if
// unknown), for the log.
bool    Menu_GameInFront(u32 *active);

// Pauses the game, shows the achievement list on the bottom screen (laid out like
// the app's: Up/Down select an achievement, A or a tap shows it in full, B goes back)
// until B or Select closes it, then resumes the game once every button is released. It plays
// the app's sounds as the app's list does (sfx.h): open, move, the ends, in full, back.
// Returns false, showing nothing, if the game couldn't be paused. With blockedWhy (a
// sentence: a plugin the game's definitions block runs, or the game isn't a version they're
// for) it shows that achievements aren't loaded, why, and blockedAdvice (what to do, or
// NULL) instead of the list.
bool    Menu_Open(Handle game, u64 titleId, const char *blockedWhy, const char *blockedAdvice);

// How setting up touch input went the last time the menu opened, for the log.
Result  Menu_TouchResult(void);

// How long the last menu's screens took to draw ("N draws, avg A ms, max M ms" and whose look), for the log.
void    Menu_Stats(char *out, size_t size);

#endif
