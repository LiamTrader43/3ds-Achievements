# 3DS Achievements

Achievements for Nintendo 3DS games, on real hardware with [Luma3DS](https://github.com/LumaTeam/Luma3DS).

A background module watches the running game's memory. When you earn an achievement, it saves the unlock, shows a banner on the bottom screen, plays a sound and turns the notification light gold. When more than three unlock at once, such as when you load a save that has already done them, they share one banner. A companion app lists every game and achievement, in 3D on the top screen, lets you search and sort your games, downloads new ones from this repository, makes an image of your progress to share, and turns your achievement points into Play Coins to spend on new themes. Your games aren't modified.

Questions, bug reports and news: join the [Discord server](https://discord.gg/MWZKkPytYc).

| Home | A game's achievements (A) |
|---|---|
| <img src="assets/screenshots/app.png" alt="The app's Home tab with Paper Mario: Sticker Star chosen in the row of recently played games over the game's art, between Mario Kart 7 on one side and New Super Mario Bros. 2 and Ocarina of Time 3D on the other, with an All 4 tile at the end of the row and the Home, Library and Store tabs at the top, and on the bottom screen its progress: 19 h 14 min played, 22 of 120 achievements, 61 of 850 points, the three latest unlocks with their pictures, and totals for all games" width="400"> | <img src="assets/screenshots/achievements.png" alt="Paper Mario: Sticker Star opened: 22 of 120 unlocked and 61 of 850 points along the top of the bottom screen, then its achievements with their pictures: Third Time's the Charm, selected, and The Blue Wizard unlocked in green, and The Blue Wizard: No Hit locked in grey and marked Missable" width="400"> |

## Supported games

| Game | Regions | Achievements | Made by |
|---|---|---|---|
| The Legend of Zelda: Ocarina of Time 3D | USA, Europe, Japan | 97 (690 points) | [LiamTrader43](https://github.com/LiamTrader43), from the [RetroAchievements set](https://retroachievements.org/game/10113) |
| Mario Kart 7 | USA, Europe, Japan (version 1.2) | 105 (814 points) | [LiamTrader43](https://github.com/LiamTrader43) |
| New Super Mario Bros. 2 | USA, Europe, Japan (also the Gold and Special Editions) | 90 (643 points) | [LiamTrader43](https://github.com/LiamTrader43) |
| Paper Mario: Sticker Star | USA, Europe, Japan | 120 (850 points) | [ArcticPenguin17](https://github.com/ArcticPenguin17) |

A game's regions and editions share one achievement list and your progress, and every achievement has its own picture.

- **Ocarina of Time 3D:** a port of the RetroAchievements set for the N64 original. Many of its conditions were tested with recordings and simulated play rather than a full playthrough, so some may need fixes.
- **Mario Kart 7:** every cup in every class including Mirror, three-star rankings, characters and kart parts, coin totals, all 32 Expert Staff Ghosts, Balloon Battle and Coin Runners won on every battle course, and challenges in races like winning without spinning out, without picking up an item, or from 8th place on the final lap. It needs the game's free 1.2 update: on an older version the start banner says so and achievements stay off. They're also off while the CTGP-7 plugin runs, since it keeps its own save.
- **New Super Mario Bros. 2:** every Koopaling, Bowser and Dry Bowser, also without getting hurt; each world's Star Coins (Moon Coins in World Star), exits including the secret ones, and Goal Pole tops; towers without a hit and Ghost Houses as Mini Mario; coin goals and time trials on chosen courses; every Rainbow Course; coin totals up to 1,000,000; and extras like beating Bowser as Mini Mario, wearing a Gold Block, or smashing through a Goal Pole as Mega Mario.
- **Paper Mario: Sticker Star:** every boss, Kamek and Bowser Jr., also without getting hurt; each world's comet pieces and blocks; all 35 Secret Doors, 16 HP-Up Hearts and 160 museum stickers and Things; Luigi hiding in Worlds 1 to 5; fighting for the Traveling Toad instead of paying; side quests like searching every trash pile; all eight Super Flags; and challenges like beating Bowser with 25 max HP or less, or recovering the Royal Stickers in reverse order.

## Installation

You need a 3DS with Luma3DS. The tracker relies on Luma's kernel extensions, so it doesn't run in emulators.

1. Install it in one of two ways:
   - **With [Universal-Updater](https://github.com/Universal-Team/Universal-Updater):** find **3DS Achievements** in it ([its Universal-DB page](https://db.universal-team.net/3ds/3ds-achievements)) and download **3DS-Achievements.cia** to get **3DS Achievements** on the HOME Menu, or **3DS-Achievements.3dsx** for the Homebrew Launcher. Either one also puts the tracker and the achievement files on your SD card.
   - **By hand:** download the zip from the [latest release](https://github.com/LiamTrader43/3ds-Achievements/releases/latest), extract it, and copy everything inside to the root of your SD card, merging with the folders already there. Then install `cias/achievements.cia` with FBI to get **3DS Achievements** on the HOME Menu, or use **Achievements** in the Homebrew Launcher instead.
2. Hold SELECT while turning on your 3DS, and in Luma's configuration turn on **Enable loading external FIRMs and modules**.
3. Open the app once after each boot to start the tracker. It keeps running after you leave the app. To have it start by itself whenever you turn on your 3DS, turn on **Start with the console** in the settings (see [Settings and themes](#settings-and-themes)).

Since version 1.4.0, the app updates itself. When a new release is out, it offers to download and install it (the app and the tracker) and restarts into the new version. It checks each time you open it, and **Check for updates** in the settings looks again. To update by hand instead, download it again in Universal-Updater, or copy a newer zip over the old files and restart your 3DS. Your unlocks are kept either way.

## Controls

| In the app | |
|---|---|
| L / R | Switch between the Home, Library and Store tabs |
| Left / Right | Choose a game on Home: the seven you played last, then **All**, which opens the Library |
| A | Open the game's achievements |
| B | Go back |
| Up / Down | Select an achievement (the list scrolls to keep it on screen) |
| Drag the touch screen | Scroll achievements |
| A, or tap an achievement | Show it in full: the whole name and description, and for one done in parts, which parts are done (B or a tap goes back, Up/Down show the next ones; when its parts don't all fit, L/R or a drag with the stylus scroll them) |
| L / R, in a list | Jump a page |
| X | Settings: the tracker, starting it with the console, patched games, the in-game menu buttons, screenshots, the theme and the sounds |
| Y | Share the open game's progress (A saves the image to the SD card, B goes back); in the Library, search your games |
| SELECT | In the Library: sort and filter your games |
| 3D slider | Depth on the top screen: the game's art sits behind the screen and the selected game comes forward |
| START | Exit |

The prompts in the bottom corners of the touch screen, like **B: Back** and **A: Open**, can be tapped too. While you choose a game, the bottom screen shows how far you are in it: achievements, points, how long you've played it, your latest unlocks, and totals for all your games.

**Home, Library and Store:** the app has three tabs, and L and R switch between them. **Home** shows the seven games you played last, the newest first, and an **All** tile that opens the Library. The **Library** has every game with achievements, as a grid of icons with how far you are in each, and the top screen shows the highlighted one. Move with the D-pad and press A to open a game, or tap it and tap it again. Press Y (or tap the search field) to search your games by name with the keyboard, and B to clear the search. Press SELECT (or tap the button beside the search field) to sort them by when you last played them, by name, by how complete they are or by points, and to show all of them or only the ones in progress, not started or completed. The **Store** is the third tab: see [Play Coins and the store](#play-coins-and-the-store).

**Play time:** the app shows how long you've played each game, from the 3DS's own play log, the one the Activity Log counts from. A game counts while it's on screen: not while it waits behind the HOME Menu, and not while the console sleeps. The log only keeps its latest events (years of play for most people), so the app keeps what it has counted in `/achievements/playtime.txt` and adds to it each time it opens. Play from before the oldest event the log still had the first time you opened the app isn't known, so a game you've had for a long time can show less than the Activity Log. Other regions of a game add up with it.

| The Library (R) | Sort and filter (SELECT) |
|---|---|
| <img src="assets/screenshots/library.png" alt="The Library tab: Mario Kart 7 highlighted, its icon, achievements, points and when it was last played on the top screen, and on the bottom screen a search field, a Recent sort button, and the four games as a grid of icons with progress bars" width="400"> | <img src="assets/screenshots/library-sort.png" alt="Sort and filter in the Library: sort by Recently played (chosen), Name, Most complete, Least complete or Most points, and show All games (chosen), In progress, Not started or Completed" width="400"> |

<img src="assets/screenshots/details-app.png" alt="One achievement in full: Covert Doorman, locked, 25 points, 82 of 120, with its description and its parts: 10 of 35 Secret Doors opened, the first ten of them shown with the done ones in green, and B: Back and R: More parts in the corners" width="400">

In a game, press **R + A + Left** to pause and see your achievements (you can pick other buttons in the settings, under **Menu buttons**). It works like the app's list: Up/Down select an achievement, L/R (or Left/Right) jump a page, and A or a tap shows the selected one in full (B or a tap goes back; L/R or a drag scroll its parts when they don't all fit). B or SELECT closes the list. The list and the banners look like the theme you chose in the app and play the sounds you chose there.

**Sharing:** with a game open, press Y to make an image of your progress in it. With the 3DS on Wi-Fi, scan the QR code on the bottom screen with a phone on the same network. A page opens with the image and a **Save image** button; on an iPhone, touch and hold the image to save it to Photos. The 3DS sends it itself, so nothing is uploaded anywhere. Press A to save the image on the SD card instead, in `/achievements/share/`.

| The share screen (Y) | The image you get |
|---|---|
| <img src="assets/screenshots/share.png" alt="The share screen: the image on the top screen, and on the bottom a QR code to scan with a phone, the link it opens, and A: Save to SD, B: Back" width="400"> | <img src="assets/screenshots/share-image.png" alt="The shared image: 3DS Achievements, the Paper Mario: Sticker Star icon in a gold frame over the game's art, its name, and a progress bar with 22/120" width="400"> |

When you open the app on Wi-Fi, it checks this repository's `main` branch and asks before downloading new games, achievements or things for the store. **Check for updates** in the settings looks again.

Patches and mods can change how a game behaves, so while Luma's game patching is on, achievements are turned off for a game with a `code.bin`, `code.bps`, `code.ips`, `code.ups` or `romfs` folder in `/luma/titles/<TitleID>/`. The start banner tells you when this happens. To earn achievements anyway, for example with a mod you trust not to affect them, turn on **Patched games** in the settings (X). Your choice is saved, and it applies the next time you start a game.

## Settings and themes

Press X for the settings. **Tracker** turns the tracker on or off, **Start with the console** is explained below and **Patched games** above.

**Menu buttons** changes the buttons that open the list in a game: press A, then hold 2 to 4 buttons until the bar fills (B alone cancels). Buttons that Luma's Rosalina menu uses can't be chosen, and if the ones you hold could get in the way while playing, such as only 2 buttons or L + R + Start, the app says why and asks before using them.

**Screenshots** saves both screens each time you unlock an achievement, with the banner on the bottom screen. They're the same files Luma makes when you take a screenshot from the Rosalina menu: BMPs in `/luma/screenshots` on the SD card, named by the date and time, with `_top.bmp` and `_bot.bmp` (and `_top_right.bmp` with the 3D slider up). They're taken the moment the banner appears, with the game still running, and written in the background while you keep playing. Only when there isn't enough free memory to hold a copy of the screens does the game pause instead, while they're written, about as long as Luma's own screenshots take. It's off until you turn it on.

**Sounds** chooses how the app sounds as you move around and open things, and what you hear in games when a banner shows or you use the list: **Air** (the default: soft pops and airy whooshes), **Felt** (muted wooden taps), **Glass** (soft bell tones), **String** (plucked guitar strings) or **Chip** (square waves like an old handheld), or **Off**. Press A on it, pick one and you hear it straight away. Sounds need the 3DS's DSP firmware, `/3ds/dspfirm.cdc` on the SD card, which most setups already have (the DSP1 app makes it). Without it the app stays silent and the setting tells you the file is missing; games still play the sounds, since they don't need it.

**Theme** opens the list of themes, with a picture of the highlighted one on the top screen: pick one with A and the app changes at once. Two come with the app: **Modern**, shown on this page, and **3DS**, which looks like the console's own System Settings and uses its system font. More are in the store, and you can [make your own](docs/creating-themes.md). The banners and the list in games take on the theme's look too.

**Check for updates** shows what the last check found: **Up to date**, a newer version of the app, games or store items waiting to download, or that GitHub couldn't be reached. Press A on it to look again for a newer app and new or updated games; it offers whatever it finds, or says you're up to date.

| Settings (X) | Choosing a theme |
|---|---|
| <img src="assets/screenshots/settings.png" alt="The settings: Start with the console off, Patched games off, and Menu buttons selected, set to R+A+Left, each with a line about what it does" width="400"> | <img src="assets/screenshots/themes.png" alt="The theme list: Modern, in use, and 3DS, each with a line about how it looks" width="400"> |

**Start with the console** starts the tracker whenever you turn on your 3DS, so you don't have to open the app first. It needs Luma3DS 13.0 or newer with a second Luma option on, **Enable game patching** (hold SELECT while turning on your 3DS); the app tells you if it's off. Be careful with game mods: with game patching on, Luma also applies any mods in `/luma/titles`. A game with mods isn't tracked while **Patched games** is off, but with it on, a mod could unlock achievements you didn't earn. The app reminds you of this before turning the setting on.

How it works: Luma starts a system module's dependencies with it, and lets a file on the SD card replace a module's list of them. So the app picks one of the system modules started at boot and writes its list, with the tracker added, to `/luma/titles/<module>/exheader.bin`. Before writing, it works out the whole boot as Luma will do it, and only uses a module where the 3DS would start normally even if the tracker couldn't start. It leaves alone the module [3DS Recorder](https://github.com/BolgarMaxym97/3ds-recorder)'s Launch On Startup uses, so both can be on. `/achievements/autostart.log` shows what it found, and `/achievements/autostart.txt` names the file. Turning the setting off removes it.

If your 3DS ever doesn't get to the HOME Menu with it on, turn it on again: the tracker notices the last start didn't finish, turns the setting off and removes the file. If that doesn't help, hold SELECT while turning on your 3DS and turn off **Enable game patching**, or delete the file named in `/achievements/autostart.txt` from the SD card. After a system update the app turns the setting off by itself, because the module it used may have changed; turn it on again to set it up for the new version.

## Play Coins and the store

Achievements earn Play Coins: 5 for every 25 points. When you open the app, it adds the coins you've earned to your 3DS's own Play Coins, the ones StreetPass Mii Plaza and other games spend. Points you earned before Play Coins were added count too. The system holds at most 300; coins past that are kept and added once you've spent some.

Spend them in the **Store**, the third tab (press R twice from Home). It lists what's for sale with your Play Coins at the top, and the top screen shows the selected item, a picture of it for a theme. Up/Down choose an item and A buys it. A theme you buy appears in the settings' theme list. New things for the store arrive with achievement downloads, without an app update, and what you've bought is kept in `/achievements/purchases.txt` on your SD card.

Some items are rewards for finishing games: unlocking every achievement in a certain game, in any game, or in a number of games. Until then they show as **Locked**, with what unlocks them, and pressing A shows how far along you are. Once unlocked they cost what the store says, often nothing.

| The Store tab | Buying (A) |
|---|---|
| <img src="assets/screenshots/store.png" alt="The Store tab: the DS theme selected, with a picture of it, its price and what it looks like on the top screen, and on the bottom screen 135 Play Coins, the DS, GameCube and Star Chart themes for 100 Play Coins each, and the Sticker Star theme, locked" width="400"> | <img src="assets/screenshots/store-buy.png" alt="Asked to buy the DS theme for 100 Play Coins: you have 135 and will have 35 left, with A: Buy and B: Cancel" width="400"> |

## Reporting a bug

Open an [issue](https://github.com/LiamTrader43/3ds-Achievements/issues) or post in the bug report forum on [Discord](https://discord.gg/MWZKkPytYc), and **attach `/achievements/tracker.log` from your SD card**. The tracker writes it as you play: which games started, every unlock, and whether it could read the game's memory. It's usually the only way to tell what went wrong. For download problems, attach `/achievements/update.log` too, `/achievements/theme.log` if a theme won't load, `/achievements/autostart.log` for **Start with the console**, and `/achievements/playtime.log` if a play time looks wrong. None of these contain personal information, only game titles, unlocks and technical details. For sharing problems, attach `/achievements/share.log`; besides technical details, it lists your 3DS's and phone's addresses on your home network.

In the issue, include:

- your console (Old or New 3DS, 2DS), its system version (bottom right of System Settings) and your Luma3DS version;
- the game and its region;
- what happened and what you expected, for example the achievement that didn't unlock or unlocked too early, and roughly when.

If the console crashed with a Luma exception screen, press A to save the crash dump and attach the newest file from `/luma/dumps/arm11/`, or a photo of the screen.

You can delete `tracker.log` any time; the tracker starts a new one.

## Adding a game

Anyone can add achievements for a game: they're plain text files in this repository, and players get them automatically once they're merged. [Adding a game](docs/adding-a-game.md) explains the format, and [Finding memory addresses for 3DS achievements](docs/finding-addresses.md) walks through finding the addresses, from planning a list to testing it on your 3DS. The easiest way to find them is [CTR Memory Engine](https://github.com/LiamTrader43/CTR-Memory-Engine), a free Windows tool made for this: it searches the memory of a game running in the [Azahar](https://azahar-emu.org/) emulator by the addresses the 3DS uses, compares saves, finds pointers, and turns what you find into lines for the definitions file.

## Making a theme

Themes are small add-ons for the app, each built from one C file. [Creating a theme](docs/creating-themes.md) explains how to make one, starting from a plain example you can restyle, and how to try it in the Azahar emulator or on your 3DS. The sources of all the themes, the store's included, are in `app/themes/`, except Modern's, which is `app/source/theme_modern.c`.

## Building

You need [devkitPro](https://devkitpro.org/) with devkitARM, libctru, `makerom` and `bannertool`, and Python 3 in devkitPro's shell: building the CIA and the store's themes runs small Python scripts. The art tools also need Pillow. In devkitPro's MSYS2 shell:

```bash
pacman -S 3ds-curl 3ds-mbedtls 3ds-zlib python
make -C sysmodule/tracker
make -C app cia
```

Then put the builds in `sysmodule/dist`, which mirrors the SD card:

```bash
cp sysmodule/tracker/tracker.cxi sysmodule/dist/luma/sysmodules/0004013000AC4102.cxi
cp app/achievements-viewer.cia sysmodule/dist/cias/achievements.cia
cp app/achievements-viewer.3dsx sysmodule/dist/3ds/achievements-viewer.3dsx
python tools/make_versions.py
```

The app's sound effects are generated from code: `tools/sound_synth.js` makes them and `app/sounds.json` lists the sound sets the settings offer. The results, `app/data/sounds.bin` and `app/source/sounds.h`, are in the repository, so you only need [Node.js](https://nodejs.org/) to change them: edit `app/sounds.json`, then run `node tools/app_sounds.js`.

What the store sells is listed in `achievements/store/items.txt`, next to the built themes it sells (the list's comments say how to add an item and what can unlock one). The app downloads them from there, so your own builds have the same store. `make -C app` builds the store's themes from `app/themes/` and copies them there again. With another version of the compiler they come out a little different, so leave those files out of a pull request that isn't about a theme.

## Credits

**Collaborators:** Swamp Puppy (UI design)

**Code**

- [rcheevos](https://github.com/RetroAchievements/rcheevos) v12.5.0, Copyright (c) 2018 RetroAchievements.org (MIT): achievement conditions
- [libctru](https://github.com/devkitPro/libctru) and devkitPro (zlib): 3DS system library and toolchain
- [curl](https://curl.se/), Copyright (c) 1996 - 2023 Daniel Stenberg and contributors (curl license): downloads
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache-2.0): HTTPS
- [zlib](https://zlib.net/) (zlib): compression for curl and the share image
- [QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library) v1.8.0, Copyright (c) Project Nayuki (MIT): the share screen's QR code

**Fonts:** [Inter](https://rsms.me/inter/), Copyright 2016 The Inter Project Authors (SIL Open Font License 1.1, see [assets/fonts/OFL.txt](assets/fonts/OFL.txt)): the Modern, GameCube and Star Chart themes, in the app and in games, and the share image. The 3DS, DS and Paper Mario: Sticker Star themes use the console's own system font, read from the 3DS, in the app and in games; none of it comes with the app.

**Achievements:** the Ocarina of Time 3D names, descriptions and points come from the community's [RetroAchievements set](https://retroachievements.org/game/10113). The conditions were rewritten for the 3DS version. The Mario Kart 7 set was made for this project, with RetroAchievements' Mario Kart Wii set as inspiration, and so was the New Super Mario Bros. 2 set, inspired by RetroAchievements' New Super Mario Bros. and New Super Mario Bros. Wii sets. The Paper Mario: Sticker Star set was made for this project by [ArcticPenguin17](https://github.com/ArcticPenguin17).

**Themes:** the Paper Mario: Sticker Star theme was made by [ArcticPenguin17](https://github.com/ArcticPenguin17), from the game's own textures. The other themes were made for this project.

**Research:** [zeldaret/oot](https://github.com/zeldaret/oot), the OoT3D Randomizer project, and [OcarinaCTRComposer](https://github.com/samaBR85/OcarinaCTRComposer) for Ocarina of Time 3D; for Mario Kart 7, the CTGP-7 project's published source, [mk7re](https://github.com/mk7re/MK7-Memory)'s memory maps and scripts, the save editors by marcrobledo, CyberYoshi64 and hax0kartik, and SFC-hacker's Mario Kart 7 Plugin Deluxe; for New Super Mario Bros. 2, KDb's RAM notes and Action Replay codes ([N3DS-Cheat-Codes](https://github.com/KimDebroye/N3DS-Cheat-Codes)), the [CTRPF AR cheat database](https://github.com/iSharingan/CTRPF-AR-CHEAT-CODES), [BigRedEditor](https://github.com/ExplosBlue/BigRedEditor)'s save layout, and the [Super Mario Wiki](https://www.mariowiki.com/); for Paper Mario: Sticker Star, yellows8's stickerhax and Brionjv's Paper Mario SS Save Editor.

**Art and sound:** game icons, titles, character art, the Triforce, the achievement pictures (made from each game's own art) and the Paper Mario: Sticker Star theme's textures belong to Nintendo. The logo, the app's icon, its 3D HOME Menu banner and banner sound, and the app's sound effects were made for this project. For Paper Mario: Sticker Star, a few sprites were ripped by DogToon64 and Fawfulthegreat64 (The Spriters Resource).

## License

GPLv3; see [LICENSE](LICENSE). Bundled third-party code keeps its own license.

This is an unofficial fan project, not affiliated with or endorsed by Nintendo or RetroAchievements. Unlocks stay on your SD card and don't appear on a RetroAchievements profile. Nintendo 3DS, The Legend of Zelda, Ocarina of Time, Mario Kart, New Super Mario Bros. and Paper Mario are trademarks of Nintendo.

## AI Disclaimer

Much of this project's code and documentation was written with the help of AI (Claude), under my direction. I decide what gets built, review the results, and test changes on real 3DS hardware before releasing them. The art and sounds aren't AI-generated: pictures come from the games themselves, official art or scripts in this repository, and the sound effects are generated from code.
