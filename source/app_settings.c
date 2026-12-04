// Settings: its buttons, and what each setting does when it changes.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "app.h"
#include "buttons.h"
#include "capture.h"
#include "lang.h"
#include "languages.h"
#include "settings.h"
#include "theme.h"
#include "thumbs.h"
#include "thumbstore.h"

#define MB (1024ull * 1024ull)

static int wrap(int value, int delta, int count)
{
    return ((value + delta) % count + count) % count;
}

static void openPage(App *app, SettingsPage page)
{
    SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
    settingsPageRows(page, rows);
    app->settings_page = page;
    app->settings_cursor = rows[0];
}

void appOpenSettings(App *app)
{
    app->overlay = OVERLAY_SETTINGS;
    app->settings_from_menu = false;
    openPage(app, SETTINGS_PAGE_MAIN);
    // The images there are now: a new one shows the next time Settings opens.
    app->background_count = backgroundList(app->config_folder, app->backgrounds, BACKGROUND_MAX_IMAGES);
}

void appOpenSettingsPageFromMenu(App *app, int page)
{
    appOpenSettings(app);
    openPage(app, (SettingsPage)page);
    app->settings_from_menu = true;
}

void appSettingsBack(App *app)
{
    if (app->settings_from_menu) {  // Back where it was opened: + > Sources.
        app->settings_from_menu = false;
        appOpenMenuOn(app, MENU_PAGE_SOURCES, MENU_SRC_NETWORK);
    } else if (app->settings_page == SETTINGS_PAGE_MAIN) {
        app->overlay = OVERLAY_NONE;
    } else {
        app->settings_cursor = settingPageOpener((SettingsPage)app->settings_page);
        app->settings_page = SETTINGS_PAGE_MAIN;
    }
}

// The background now chosen, 0 for none and i + 1 for backgrounds[i].
static size_t backgroundIndex(const App *app)
{
    for (size_t i = 0; i < app->background_count; i++)
        if (strcmp(app->backgrounds[i], app->config.background) == 0)
            return i + 1;
    return 0;
}

static void changeBackground(App *app, int delta, uint64_t now_ns)
{
    int choices = (int)app->background_count + 1;
    if (choices == 1) {
        char message[NOTICE_TEXT_MAX];
        snprintf(message, sizeof(message), T("Put JPEG, PNG or WebP images in %s/Backgrounds first."),
                 app->config_folder);
        appToast(app, message, now_ns);
        return;
    }
    int index = wrap((int)backgroundIndex(app), delta, choices);
    const char *name = index == 0 ? "" : app->backgrounds[index - 1];
    snprintf(app->config.background, sizeof(app->config.background), "%s", name);
    if (!backgroundLoad(app->config_folder, name, app->config.background_blur))
        appNotify(app, NOTICE_ERROR, T("That image couldn't be opened."), now_ns);
}

void appUseLanguage(App *app)
{
    if (!languageUse(app->config.language))
        snprintf(app->config.language, sizeof(app->config.language), "%s", "en");  // Gone: English.
    snprintf(app->config.language_name, sizeof(app->config.language_name), "%s",
             languageName(languageIndex(app->config.language)));
}

void appStartLanguages(App *app)
{
    char folder[sizeof(app->config_folder) + 8];
    snprintf(folder, sizeof(folder), "%s/lang", app->config_folder);
    mkdir(folder, 0777);  // Where to put more languages' files, there to be seen.
    languagesFind(folder);
    appUseLanguage(app);
}

// Where the console's captures show. Looked for again once they're wanted and weren't.
static void changeCaptures(App *app, int delta, uint64_t now_ns)
{
    Config *c = &app->config;
    bool was_off = c->captures == CAPTURES_OFF;
    c->captures = wrap(c->captures, delta, CAPTURES_COUNT);
    if (c->captures == CAPTURES_OFF && app->album_open && captureIsRoot(app->album_path))
        appGridBack(app);  // Their album is gone.
    appViewerClose(app);
    appRebuildGrids(app);
    if (was_off && c->captures != CAPTURES_OFF)
        appScan(app, false, now_ns);
}

// Those in the console's memory: looked for once turned on, gone from the grids once off.
static void changeCapturesMemory(App *app, uint64_t now_ns)
{
    Config *c = &app->config;
    c->captures_memory = !c->captures_memory;
    appViewerClose(app);
    appRebuildGrids(app);
    if (c->captures != CAPTURES_OFF)
        appScan(app, false, now_ns);
}

void appChangeSetting(App *app, int row, int delta, uint64_t now_ns)
{
    Config *c = &app->config;
    switch (row) {
    case SETTING_LANGUAGE:  // Through the languages found: English, those in the app, config/lang's files.
        snprintf(c->language, sizeof(c->language), "%s",
                 languageId(wrap(languageIndex(c->language), delta, languagesCount())));
        appUseLanguage(app);
        break;
    case SETTING_ACCENT: c->accent = wrap(c->accent, delta, THEME_ACCENT_COUNT); break;
    case SETTING_BACKGROUND: changeBackground(app, delta, now_ns); break;
    case SETTING_BLUR:
        c->background_blur = wrap(c->background_blur, delta, BLUR_COUNT);
        backgroundSetBlur(c->background_blur);
        break;
    case SETTING_CLOCK: c->clock_24h = !c->clock_24h; break;
    case SETTING_QUALITY:
        c->quality = wrap(c->quality, delta, QUALITY_COUNT);
        appViewerDrop(app);  // Read again at the new size.
        break;
    case SETTING_GPS: c->show_gps = !c->show_gps; break;
    case SETTING_CAPTURES: changeCaptures(app, delta, now_ns); break;
    case SETTING_CAPTURES_MEMORY: changeCapturesMemory(app, now_ns); break;
    case SETTING_NET_UNSIGNED: appNetworkActivate(app, row, now_ns); return;  // Saved there.
    case SETTING_UPDATE_AUTO: appUpdatesToggle(app, now_ns); return;  // Saved there.
    case SETTING_SHOW_SECONDS: c->show_seconds = configShowSecondsStep(c->show_seconds, delta); break;
    case SETTING_SHOW_ORDER: c->show_order = wrap(c->show_order, delta, SHOW_ORDER_COUNT); break;
    case SETTING_SHOW_TRANSITION: c->show_transition = wrap(c->show_transition, delta, SHOW_TRANSITION_COUNT); break;
    case SETTING_SHOW_LANDSCAPE: c->show_landscape = !c->show_landscape; break;
    case SETTING_CACHE_LIMIT:
        c->cache_mb = configCacheStep(c->cache_mb, delta);
        thumbStoreSetLimit((uint64_t)c->cache_mb * MB);
        break;
    default: return;
    }
    appSaveConfig(app, now_ns);
}

void appActivateSetting(App *app, int row, uint64_t now_ns)
{
    SettingsPage page;
    if (settingOpensPage((SettingRow)row, &page)) {
        openPage(app, page);
    } else if (appNetworkActivate(app, row, now_ns)) {
        // Its rows: typed, tested or forgotten there.
    } else if (row == SETTING_CREDITS) {
        app->overlay = OVERLAY_ABOUT;
    } else if (row == SETTING_UPDATE_NOW) {
        appUpdatesActivate(app, now_ns);
    } else if (row == SETTING_FOLDER) {
        appOpenPicker(app, OVERLAY_SETTINGS);
    } else if (row == SETTING_COPY_FOLDER) {
        appOpenCopyPicker(app);
    } else if (row == SETTING_RESCAN) {
        app->overlay = OVERLAY_NONE;
        appScan(app, true, now_ns);
    } else if (row == SETTING_CACHE_CLEAR) {
        thumbStoreClear();
        thumbsClear();
        appNotify(app, NOTICE_DONE, T("The thumbnails were removed from the card."), now_ns);
    } else {
        appChangeSetting(app, row, 1, now_ns);
    }
}

static void cacheSize(char *out, size_t size)
{
    uint64_t bytes;
    size_t count;
    out[0] = '\0';
    if (thumbStoreSize(&bytes, &count))
        snprintf(out, size, T("%.1f MB now"), (double)bytes / (double)MB);
}

void appSettingValue(const App *app, int row, char *out, size_t size)
{
    const Config *c = &app->config;
    out[0] = '\0';
    switch (row) {
    case SETTING_ABOUT: snprintf(out, size, "KaiPhotos %s", KAIPHOTOS_VERSION); break;
    case SETTING_FOLDER: snprintf(out, size, "%s", c->library); break;
    case SETTING_COPY_FOLDER: appCopyFolder(app, out, size); break;
    case SETTING_CACHE_LIMIT:
        if (c->cache_mb)
            snprintf(out, size, "%d MB", c->cache_mb);
        else
            snprintf(out, size, "%s", T("None"));
        break;
    case SETTING_CACHE_CLEAR: cacheSize(out, size); break;
    case SETTING_LANGUAGE: snprintf(out, size, "%s", c->language_name[0] ? c->language_name : "English"); break;
    case SETTING_ACCENT: snprintf(out, size, "%s", themeAccentName(c->accent)); break;
    case SETTING_BACKGROUND: snprintf(out, size, "%s", c->background[0] ? c->background : T("None")); break;
    case SETTING_BLUR: snprintf(out, size, "%s", backgroundBlurName(c->background_blur)); break;
    case SETTING_CLOCK: snprintf(out, size, "%s", c->clock_24h ? T("24-hour (21:47)") : T("12-hour (9:47 PM)")); break;
    case SETTING_QUALITY: snprintf(out, size, "%s", settingsQualityName(c->quality)); break;
    case SETTING_GPS: snprintf(out, size, "%s", c->show_gps ? T("On") : T("Off")); break;
    case SETTING_CAPTURES: snprintf(out, size, "%s", settingsCapturesName(c->captures)); break;
    case SETTING_CAPTURES_MEMORY: snprintf(out, size, "%s", c->captures_memory ? T("On") : T("Off")); break;
    case SETTING_OPEN_NETWORK:
    case SETTING_NET_ADDRESS:
    case SETTING_NET_ACCOUNT:
    case SETTING_NET_UNSIGNED: appNetworkValue(row, out, size); break;
    case SETTING_UPDATE_AUTO: snprintf(out, size, "%s", c->update_check ? T("On") : T("Off")); break;
    case SETTING_UPDATE_NOW: appUpdatesValue(app, out, size); break;
    case SETTING_SHOW_SECONDS: snprintf(out, size, T("%d seconds"), c->show_seconds); break;
    case SETTING_SHOW_ORDER: snprintf(out, size, "%s", settingsShowOrderName(c->show_order)); break;
    case SETTING_SHOW_TRANSITION: snprintf(out, size, "%s", settingsTransitionName(c->show_transition)); break;
    case SETTING_SHOW_LANDSCAPE: snprintf(out, size, "%s", c->show_landscape ? T("On") : T("Off")); break;
    default: break;
    }
}

// Up or down a row on the page shown, wrapping.
static void moveCursor(App *app, int delta)
{
    SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
    int count = settingsPageRows((SettingsPage)app->settings_page, rows), at = 0;
    for (int i = 0; i < count; i++)
        if ((int)rows[i] == app->settings_cursor)
            at = i;
    app->settings_cursor = rows[wrap(at, delta, count)];
}

void appSettingsButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    if (pressed & HidNpadButton_Plus) {
        app->overlay = OVERLAY_NONE;
        return;
    }
    if (pressed & BUTTONS_UP)
        moveCursor(app, -1);
    if (pressed & BUTTONS_DOWN)
        moveCursor(app, 1);
    int row = app->settings_cursor;
    SettingsPage page;
    if (settingsRowEditable((SettingRow)row)) {
        if (pressed & BUTTONS_LEFT)
            appChangeSetting(app, row, -1, now_ns);
        if (pressed & BUTTONS_RIGHT)
            appChangeSetting(app, row, 1, now_ns);
    } else if ((pressed & BUTTONS_RIGHT) && settingOpensPage((SettingRow)row, &page)) {
        appActivateSetting(app, row, now_ns);
        return;
    }
    if (pressed & HidNpadButton_A)
        appActivateSetting(app, app->settings_cursor, now_ns);
    else if (pressed & HidNpadButton_B)
        appSettingsBack(app);
}
