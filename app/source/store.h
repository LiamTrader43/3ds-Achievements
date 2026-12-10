#ifndef STORE_H
#define STORE_H

// The store: things to buy with the system's Play Coins (rewards.c gives them for achievement
// points). Its files are in /achievements/store: the list of what's for sale (items.txt) and each
// theme item's add-on (<theme>.theme). They come from the repository's achievements/store/ like
// games' files (update.c), so items are added without a new app. What's been bought is kept in
// /achievements/purchases.txt, one item ID per line, so a purchase stays bought; a bought theme is
// copied to /achievements/themes, where the app's themes are.

#include <3ds.h>

#include "games.h"

typedef struct
{
    const char *id;             // saved in purchases.txt: never change it once it's for sale
    const char *name;
    const char *description;    // one or two lines
    int         price;          // Play Coins
    const u16  *icon;           // 48x48 like a trophy, or NULL for the store's bag (always, for now)
    const char *theme;          // the add-on theme it installs (/achievements/store/<theme>.theme,
                                // copied to /achievements/themes/<theme>.theme), or NULL
} StoreItem;

#define STORE_DIR           "/achievements/store"

// Store_Buy: purchases.txt couldn't be written (nothing was spent).
#define STORE_NOT_SAVED     MAKERESULT(RL_PERMANENT, RS_CANCELED, RM_APPLICATION, RD_NO_DATA)
// Store_Buy: the item's file isn't on the SD card (yet), isn't one this app can use, or couldn't be
// copied to where it's used (nothing was spent).
#define STORE_FILE_MISSING  ((Result)0xE0000101)
#define STORE_FILE_DAMAGED  ((Result)0xE0000102)
#define STORE_FILE_WRITE    ((Result)0xE0000104)
// Store_Buy: the item is locked (Store_Lock): what unlocks it isn't done yet.
#define STORE_LOCKED        ((Result)0xE0000105)

// What unlocks an item: nothing (it can be bought), finishing a game (every achievement unlocked),
// or finishing a number of games (1: any game). Its line in the list says which: "complete:<TitleID>",
// "complete:<number>" or "complete:any" after the item's value.
enum { STORE_LOCK_NONE, STORE_LOCK_GAME, STORE_LOCK_GAMES };
typedef struct
{
    int         kind;           // STORE_LOCK_*
    u64         titleId;        // STORE_LOCK_GAME: the game
    const char *game;           // and its title, or NULL if it isn't on the SD card
    int         games;          // STORE_LOCK_GAMES: how many games
    int         done, of;       // how far along: the game's achievements unlocked of all, or games finished of games
} StoreLock;

// Reads what's for sale and which items have been bought. Call before the others, and again
// when the store's files have changed (Store_Item's pointers from before are then no good).
void             Store_Load(void);

// Puts back what bought items installed, from their store files, if it's gone (a theme file
// deleted) or isn't the same as the store's (the theme was updated). Call after Store_Load, before
// the themes are read.
void             Store_Restore(void);

// What's for sale, in the order the store lists it.
int              Store_Count(void);
const StoreItem *Store_Item(int i);

// Whether item i, or the item with this ID, has been bought (for what the items unlock).
bool             Store_Owned(int i);
bool             Store_OwnedId(const char *id);
int              Store_OwnedCount(void);

// The games, for the items finishing them unlocks. Call after they're read, and whenever they're
// read again (it keeps the pointer).
void             Store_SetGames(const Game *games, int count);

// What unlocks item i (*lock), and whether it's locked now: not bought, and that isn't done yet.
bool             Store_Lock(int i, StoreLock *lock);

// What unlocks item i as a short line for the store's list ("100% Mario Kart 7 to unlock"), or
// NULL if it isn't locked. (Theme API 10.)
const char      *Store_Needs(int i);

// Buys item i: saves it as bought, then takes its price from the system's Play Coins (none for an
// item that costs 0). If the coins can't be taken (REWARDS_NOT_ENOUGH, or an error), it's saved as
// not bought again. A locked item isn't bought (STORE_LOCKED). *coins: the Play Coins after (-1 if
// they couldn't be read, or weren't: a free item).
Result           Store_Buy(int i, int *coins);

#endif
