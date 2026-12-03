// The + menu and its pages, the first run's welcome, and the folder picker.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "app.h"
#include "buttons.h"
#include "lang.h"
#include "settings.h"
#include "util.h"

#define CARD "sdmc:/"
#define WELCOME_ROWS 2

static const MenuItem PAGES[MENU_PAGE_COUNT][MENU_MAX_ROWS] = {
    {MENU_RESCAN, MENU_SHOW, MENU_VIEW, MENU_SEND, MENU_SETTINGS, MENU_EXIT},
    {MENU_SHOW_THESE, MENU_SHOW_SHUFFLED, MENU_SHOW_FAVORITES, MENU_ITEM_COUNT},
    {MENU_ORDER, MENU_GROUP, MENU_GRID, MENU_ITEM_COUNT},
#ifdef KAI_SHARE  // Sharing on the local network (app_share.c), built only when asked for.
    {MENU_SEND_WHAT, MENU_SEND_CARD, MENU_SEND_NETWORK, MENU_SEND_SHARE, MENU_ITEM_COUNT},
#else
    {MENU_SEND_WHAT, MENU_SEND_CARD, MENU_SEND_NETWORK, MENU_ITEM_COUNT},
#endif
    {MENU_EXIT_YES, MENU_EXIT_NO, MENU_ITEM_COUNT},
};

static int wrap(int value, int delta, int count)
{
    return ((value + delta) % count + count) % count;
}

// --- The menu ---

int appMenuRows(const App *app, MenuItem rows[MENU_MAX_ROWS])
{
    int n = 0;
    while (n < MENU_MAX_ROWS && PAGES[app->menu_page][n] != MENU_ITEM_COUNT) {
        rows[n] = PAGES[app->menu_page][n];
        n++;
    }
    return n;
}

const char *appMenuLabel(MenuItem item)
{
    static const char *const LABELS[MENU_ITEM_COUNT] = {
        N_("Look for photos again"), N_("Slideshow"), N_("View"), N_("Copy and share"), N_("Settings"),
        N_("Exit KaiPhotos"),
        N_("Play these photos"), N_("Play these photos shuffled"), N_("Play the favorites"),
        N_("Order"), N_("Groups"), N_("Size"),
        N_("Photos"), N_("Copy to the microSD"), N_("Send to the network folder"), N_("Share on the local network"),
        N_("Exit"), N_("Cancel"),
    };
    return (int)item >= 0 && item < MENU_ITEM_COUNT ? T(LABELS[item]) : "";
}

void appMenuValue(const App *app, MenuItem item, char *out, size_t size)
{
    if (item == MENU_SEND_WHAT) {
        appSendWhatValue(app, out, size);
        return;
    }
    const char *value = item == MENU_ORDER   ? settingsOrderName(app->config.order)
                        : item == MENU_GROUP ? settingsGroupName(app->config.group)
                        : item == MENU_GRID  ? settingsGridName(app->config.grid_size)
                                             : "";
    snprintf(out, size, "%s", value);
}

bool appMenuOpens(MenuItem item)
{
    return item == MENU_SHOW || item == MENU_VIEW || item == MENU_SEND;
}

static void openPage(App *app, MenuPage page)
{
    app->overlay = page == MENU_PAGE_EXIT ? OVERLAY_EXIT : OVERLAY_MENU;
    app->menu_page = page;
    app->menu_cursor = 0;
}

void appOpenMenu(App *app)
{
    openPage(app, MENU_PAGE_MAIN);
}

void appMenuBack(App *app)
{
    if (app->menu_page == MENU_PAGE_SHOW || app->menu_page == MENU_PAGE_VIEW || app->menu_page == MENU_PAGE_SEND) {
        MenuItem from = app->menu_page == MENU_PAGE_SHOW ? MENU_SHOW : app->menu_page == MENU_PAGE_VIEW ? MENU_VIEW
                                                                                                         : MENU_SEND;
        openPage(app, MENU_PAGE_MAIN);
        for (int i = 0; i < MENU_MAX_ROWS && PAGES[MENU_PAGE_MAIN][i] != MENU_ITEM_COUNT; i++)
            if (PAGES[MENU_PAGE_MAIN][i] == from)
                app->menu_cursor = i;
    } else {
        app->overlay = OVERLAY_NONE;
    }
}

static void playFrom(App *app, GridView *g, size_t at, ShowOrder order, uint64_t now_ns)
{
    app->overlay = OVERLAY_NONE;
    if (!g->list.count)
        appToast(app, T("There are no photos to show."), now_ns);
    else
        appShowFrom(app, g, at < g->list.count ? at : 0, order, now_ns);
}

// What's shown: the open photo's grid, or the one behind the menu.
static void playThese(App *app, ShowOrder order, uint64_t now_ns)
{
    if (app->viewer.open) {
        playFrom(app, app->viewer.from, app->viewer.at, order, now_ns);
        return;
    }
    GridView *g = appGrid(app);
    playFrom(app, g, g->cursor >= g->albums.count ? g->cursor - g->albums.count : 0, order, now_ns);
}

static void playFavorites(App *app, uint64_t now_ns)
{
    appViewerClose(app);
    app->album_open = false;
    appSetView(app, VIEW_FAVORITES);
    playFrom(app, appGrid(app), 0, (ShowOrder)app->config.show_order, now_ns);
}

static void changeView(App *app, MenuItem item, int delta, uint64_t now_ns)
{
    Config *c = &app->config;
    if (item == MENU_ORDER)
        c->order = wrap(c->order, delta, ORDER_COUNT);
    else if (item == MENU_GROUP)
        c->group = wrap(c->group, delta, GROUP_COUNT);
    else
        c->grid_size = wrap(c->grid_size, delta, 3);
    // The viewer's photos change order too: it stays on its photo.
    long photo = appViewerPhoto(app);
    appRebuildGrids(app);
    if (photo >= 0) {
        long at = photoListFind(&app->viewer.from->list, (uint32_t)photo);
        if (at >= 0)
            app->viewer.at = (size_t)at;
        else
            appViewerClose(app);
    }
    appSaveConfig(app, now_ns);
}

void appMenuChoose(App *app, MenuItem item, uint64_t now_ns)
{
    switch (item) {
    case MENU_RESCAN:
        app->overlay = OVERLAY_NONE;
        appScan(app, true, now_ns);
        break;
    case MENU_SHOW: openPage(app, MENU_PAGE_SHOW); break;
    case MENU_VIEW: openPage(app, MENU_PAGE_VIEW); break;
    case MENU_SEND: appOpenSendPage(app); break;
    case MENU_SEND_WHAT: appSendChangeWhat(app, 1); break;
    case MENU_SEND_CARD:
    case MENU_SEND_NETWORK:
    case MENU_SEND_SHARE: appSendChoose(app, item, now_ns); break;
    case MENU_SETTINGS: appOpenSettings(app); break;
    case MENU_EXIT: openPage(app, MENU_PAGE_EXIT); break;
    case MENU_SHOW_THESE: playThese(app, SHOW_IN_ORDER, now_ns); break;
    case MENU_SHOW_SHUFFLED: playThese(app, SHOW_SHUFFLED, now_ns); break;
    case MENU_SHOW_FAVORITES: playFavorites(app, now_ns); break;
    case MENU_ORDER:
    case MENU_GROUP:
    case MENU_GRID: changeView(app, item, 1, now_ns); break;
    case MENU_EXIT_YES: app->quit = true; break;
    default: app->overlay = OVERLAY_NONE; break;
    }
}

static void menuButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    MenuItem rows[MENU_MAX_ROWS];
    int count = appMenuRows(app, rows);
    if (pressed & HidNpadButton_Plus) {  // Again asks, and once more exits.
        if (app->overlay == OVERLAY_EXIT)
            app->quit = true;
        else
            openPage(app, MENU_PAGE_EXIT);
        return;
    }
    if (pressed & BUTTONS_UP)
        app->menu_cursor = wrap(app->menu_cursor, -1, count);
    if (pressed & BUTTONS_DOWN)
        app->menu_cursor = wrap(app->menu_cursor, 1, count);
    MenuItem item = rows[app->menu_cursor];
    if (pressed & HidNpadButton_B)
        appMenuBack(app);
    else if (pressed & HidNpadButton_A)
        appMenuChoose(app, item, now_ns);
    else if (app->menu_page == MENU_PAGE_VIEW && (pressed & (BUTTONS_LEFT | BUTTONS_RIGHT)))
        changeView(app, item, pressed & BUTTONS_LEFT ? -1 : 1, now_ns);
    else if (item == MENU_SEND_WHAT && (pressed & (BUTTONS_LEFT | BUTTONS_RIGHT)))
        appSendChangeWhat(app, pressed & BUTTONS_LEFT ? -1 : 1);
    else if ((pressed & BUTTONS_RIGHT) && appMenuOpens(item))
        appMenuChoose(app, item, now_ns);
}

// --- The welcome ---

void appWelcomeChoose(App *app, int row, uint64_t now_ns)
{
    if (row == 0) {
        app->overlay = OVERLAY_NONE;
        mkdir(CONFIG_DEFAULT_LIBRARY, 0777);  // There to be found when copying photos.
        appUseLibrary(app, CONFIG_DEFAULT_LIBRARY, now_ns);
    } else {
        appOpenPicker(app, OVERLAY_WELCOME);
    }
}

static void welcomeButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    if (pressed & HidNpadButton_Plus) {
        openPage(app, MENU_PAGE_EXIT);
        return;
    }
    if (pressed & (BUTTONS_UP | BUTTONS_DOWN))
        app->welcome_cursor = (app->welcome_cursor + 1) % WELCOME_ROWS;
    if (pressed & HidNpadButton_A)
        appWelcomeChoose(app, app->welcome_cursor, now_ns);
}

// --- The folder picker ---

static int compareNames(const void *a, const void *b)
{
    return utilCompareNames(a, b);
}

static void readPicker(App *app)
{
    app->picker_count = app->picker_cursor = 0;
    if (!app->picker_names)
        app->picker_names = malloc(PICKER_MAX * sizeof(*app->picker_names));
    DIR *dir = app->picker_names ? opendir(app->picker_path) : NULL;
    struct dirent *entry;
    while (dir && app->picker_count < PICKER_MAX && (entry = readdir(dir)) != NULL) {
        size_t n = strlen(entry->d_name);
        bool own = strcmp(app->picker_path, CARD) == 0 && strcasecmp(entry->d_name, "Nintendo") == 0;
        if (entry->d_name[0] == '.' || entry->d_type != DT_DIR || own || n >= sizeof(app->picker_names[0]))
            continue;
        memcpy(app->picker_names[app->picker_count++], entry->d_name, n + 1);
    }
    if (dir)
        closedir(dir);
    if (app->picker_count)
        qsort(app->picker_names, (size_t)app->picker_count, sizeof(*app->picker_names), compareNames);
}

// At the card's top there is no folder above: the cursor's row -1 isn't there.
static bool pickerHasUp(const App *app)
{
    return strcmp(app->picker_path, CARD) != 0;
}

void appOpenPicker(App *app, Overlay back)
{
    DIR *dir = app->config.library[0] ? opendir(app->config.library) : NULL;
    snprintf(app->picker_path, sizeof(app->picker_path), "%s", dir ? app->config.library : CARD);
    if (dir)
        closedir(dir);
    app->picker_back = back;
    app->picker_copies = false;
    app->overlay = OVERLAY_PICKER;
    readPicker(app);
}

void appOpenCopyPicker(App *app)
{
    char folder[PHOTO_PATH_MAX];
    appCopyFolder(app, folder, sizeof(folder));
    DIR *dir = opendir(folder);
    if (dir) {
        closedir(dir);
        snprintf(app->picker_path, sizeof(app->picker_path), "%s", folder);
    } else {  // Not made yet: where it would be.
        snprintf(app->picker_path, sizeof(app->picker_path), "%s", app->config.library[0] ? app->config.library : CARD);
    }
    app->picker_back = OVERLAY_SETTINGS;
    app->picker_copies = true;
    app->overlay = OVERLAY_PICKER;
    readPicker(app);
}

void appPickerOpen(App *app, int row)
{
    char path[PHOTO_PATH_MAX];
    size_t n = strlen(app->picker_path);
    if (row < 0) {
        char *slash = n > 1 ? strrchr(app->picker_path, '/') : NULL;
        if (!pickerHasUp(app) || !slash)
            return;
        bool top = slash == strchr(app->picker_path, '/');
        slash[top ? 1 : 0] = '\0';  // "sdmc:/" keeps its slash.
    } else {
        const char *separator = n && app->picker_path[n - 1] == '/' ? "" : "/";
        if (row >= app->picker_count)
            return;
        int w = snprintf(path, sizeof(path), "%s%s%s", app->picker_path, separator, app->picker_names[row]);
        if (w <= 0 || (size_t)w >= sizeof(path))
            return;
        memcpy(app->picker_path, path, sizeof(path));
    }
    readPicker(app);
}

void appPickerUse(App *app, uint64_t now_ns)
{
    app->overlay = app->picker_back == OVERLAY_SETTINGS ? OVERLAY_SETTINGS : OVERLAY_NONE;
    if (!app->picker_copies) {
        appUseLibrary(app, app->picker_path, now_ns);
        return;
    }
    snprintf(app->config.copy_folder, sizeof(app->config.copy_folder), "%s", app->picker_path);
    appSaveConfig(app, now_ns);
}

void appPickerCancel(App *app)
{
    app->overlay = app->picker_back;
}

static void pickerButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    int first = pickerHasUp(app) ? -1 : 0, count = app->picker_count - first;
    if (count > 0) {
        if (pressed & BUTTONS_UP)
            app->picker_cursor = wrap(app->picker_cursor - first, -1, count) + first;
        if (pressed & BUTTONS_DOWN)
            app->picker_cursor = wrap(app->picker_cursor - first, 1, count) + first;
    }
    if (pressed & HidNpadButton_A)
        appPickerOpen(app, app->picker_cursor);
    else if (pressed & HidNpadButton_B) {
        if (pickerHasUp(app))
            appPickerOpen(app, -1);
        else
            appPickerCancel(app);
    } else if (pressed & HidNpadButton_Y) {
        appPickerUse(app, now_ns);
    } else if (pressed & HidNpadButton_Minus) {
        appPickerCancel(app);
    }
}

// --- All of them ---

void appOverlayOut(App *app)
{
    switch (app->overlay) {
    case OVERLAY_WELCOME: break;
    case OVERLAY_PICKER: appPickerCancel(app); break;
    case OVERLAY_ABOUT: app->overlay = OVERLAY_SETTINGS; break;
    case OVERLAY_NEXTCLOUD: appNextcloudCancel(app); break;
    case OVERLAY_TRANSFER: break;  // Only its Stop stops it.
    case OVERLAY_EXIT: app->overlay = app->config.library[0] ? OVERLAY_NONE : OVERLAY_WELCOME; break;
    default: app->overlay = OVERLAY_NONE; break;
    }
}

void appHandleOverlay(App *app, uint64_t pressed, uint64_t now_ns)
{
    switch (app->overlay) {
    case OVERLAY_WELCOME: welcomeButtons(app, pressed, now_ns); break;
    case OVERLAY_MENU:
    case OVERLAY_EXIT: menuButtons(app, pressed, now_ns); break;
    case OVERLAY_PICKER: pickerButtons(app, pressed, now_ns); break;
    case OVERLAY_ABOUT:
        if (pressed & (HidNpadButton_A | HidNpadButton_B | HidNpadButton_Plus))
            appOverlayOut(app);
        break;
    case OVERLAY_NEXTCLOUD:
        if (pressed & (HidNpadButton_B | HidNpadButton_Plus))
            appOverlayOut(app);
        break;
    case OVERLAY_TRANSFER:
        if (pressed & HidNpadButton_B)
            appSendStop(app);
        break;
#ifdef KAI_SHARE
    case OVERLAY_SHARE:
        if (pressed & (HidNpadButton_B | HidNpadButton_Plus))
            appShareClose(app);
        break;
#endif
    default: appSettingsButtons(app, pressed, now_ns); break;
    }
    // No library yet: closing the question comes back to the welcome.
    if (app->overlay == OVERLAY_NONE && !app->config.library[0])
        app->overlay = OVERLAY_WELCOME;
}
