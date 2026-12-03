// The Settings pages and their rows (as KaiPlayer's and KaiVideo's). Pure
// logic; app_settings.c applies them and ui_settings.c draws them.
#pragma once

#include <stdbool.h>

typedef enum {
    // The main page.
    SETTING_OPEN_LIBRARY,
    SETTING_OPEN_SHOW,
    SETTING_OPEN_DISPLAY,
    SETTING_ABOUT,        // Its page; shows the version.
    // Library.
    SETTING_FOLDER,
    SETTING_COPY_FOLDER,  // Where copies go (app_send.c).
    SETTING_CAPTURES,
    SETTING_CAPTURES_MEMORY,
    SETTING_RESCAN,
    SETTING_CACHE_LIMIT,
    SETTING_CACHE_CLEAR,
    // The network folder (dav.h): its page's opener on the main page, then its rows.
    SETTING_OPEN_NETWORK,
    SETTING_NET_ADDRESS,
    SETTING_NET_ACCOUNT,
    SETTING_NET_NEXTCLOUD,  // Signs in to Nextcloud (nclogin.h).
    SETTING_NET_TEST,
    SETTING_NET_UNSIGNED,
    SETTING_NET_FORGET,
    // Slideshow.
    SETTING_SHOW_SECONDS,
    SETTING_SHOW_ORDER,
    SETTING_SHOW_TRANSITION,
    SETTING_SHOW_LANDSCAPE,
    // Display.
    SETTING_LANGUAGE,
    SETTING_ACCENT,
    SETTING_BACKGROUND,
    SETTING_BLUR,
    SETTING_CLOCK,
    SETTING_QUALITY,
    SETTING_GPS,
    // About.
    SETTING_CREDITS,
    SETTING_UPDATE_AUTO,
    SETTING_UPDATE_NOW,
    SETTING_COUNT,
} SettingRow;

typedef enum {
    SETTINGS_PAGE_MAIN,
    SETTINGS_PAGE_LIBRARY,
    SETTINGS_PAGE_SHOW,
    SETTINGS_PAGE_DISPLAY,
    SETTINGS_PAGE_ABOUT,
    SETTINGS_PAGE_NETWORK,
    SETTINGS_PAGE_COUNT,
} SettingsPage;

#define SETTINGS_PAGE_MAX_ROWS 8

// The rows of a page, in order. Returns how many.
int settingsPageRows(SettingsPage page, SettingRow rows[SETTINGS_PAGE_MAX_ROWS]);
const char *settingsPageTitle(SettingsPage page);
// True for a row that opens a page, and which.
bool settingOpensPage(SettingRow row, SettingsPage *page);
// The main page's row that opens a page (the cursor goes back on it when the page closes).
SettingRow settingPageOpener(SettingsPage page);
const char *settingsRowLabel(SettingRow row);
// A line saying what the row does, shown at the panel's foot for the one picked.
const char *settingsRowHelp(SettingRow row);
// True for rows changed with left and right; the others open something with A.
bool settingsRowEditable(SettingRow row);

// The names of the choices (PhotoOrder, PhotoGroup, the grid's sizes).
const char *settingsOrderName(int order);
const char *settingsGroupName(int group);
const char *settingsGridName(int size);
const char *settingsShowOrderName(int order);
const char *settingsTransitionName(int transition);
const char *settingsQualityName(int quality);
const char *settingsCapturesName(int captures);
