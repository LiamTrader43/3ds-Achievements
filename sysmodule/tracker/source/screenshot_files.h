#ifndef SCREENSHOT_FILES_H
#define SCREENSHOT_FILES_H

// The app's Screenshots setting (shared with the app's tracker.c): while it's on, the tracker
// saves both screens, banner included, when an achievement unlocks (screenshot.h).

#define SCREENSHOT_FLAG_PATH    "/achievements/take_screenshots"    // exists while the setting is on
#define SCREENSHOT_FOLDER       "/luma/screenshots"                 // Luma's own screenshots' folder

#endif
