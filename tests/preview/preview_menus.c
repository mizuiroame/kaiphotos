// The + menu's groups that came with the menus' new order (docs/menus.md):
// Favorites and Sources, each by buttons and by taps.
#include <string.h>

#include "buttons.h"
#include "preview.h"
#include "settings.h"

static void openGroup(App *app, MenuItem group)
{
    press(app, HidNpadButton_Plus);
    menuTo(app, group);
    press(app, HidNpadButton_A);
}

static void favoritesGroup(App *app)
{
    size_t before = app->favorites.count;
    openGroup(app, MENU_FAVORITES);
    expect(app->menu_page == MENU_PAGE_FAVORITES && menuRow(app, MENU_FAV_ADD) == 0,
           "Favorites: the photo picked can be added");
    render("menu_favorites", app);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_NONE && app->favorites.count == before + 1, "A adds it, and the menu closes");
    openGroup(app, MENU_FAVORITES);
    expect(menuRow(app, MENU_FAV_REMOVE) == 0, "now it can be removed");
    expect(tap(app, HIT_MENU_ITEM, MENU_FAV_REMOVE) && app->favorites.count == before, "a tap removes it");
    openGroup(app, MENU_FAVORITES);
    expect(tap(app, HIT_MENU_ITEM, MENU_FAV_OPEN) && app->view == VIEW_FAVORITES && app->overlay == OVERLAY_NONE,
           "Show the favorites opens their tab");
    appSetView(app, VIEW_ALBUMS);
    appGridCursorTo(app, 0);  // An album: no photo picked.
    openGroup(app, MENU_FAVORITES);
    expect(menuRow(app, MENU_FAV_ADD) < 0 && menuRow(app, MENU_FAV_OPEN) == 0, "on an album, only Show the favorites");
    press(app, HidNpadButton_B);
    press(app, HidNpadButton_B);
    appSetView(app, VIEW_PHOTOS);
}

static void sourcesGroup(App *app)
{
    openGroup(app, MENU_SOURCES);
    expect(app->menu_page == MENU_PAGE_SOURCES, "Sources opens its page");
    render("menu_sources", app);
    int captures = app->config.captures;
    menuTo(app, MENU_SRC_CAPTURES);
    press(app, HidNpadButton_Right);
    expect(app->config.captures != captures, "right changes where captures show");
    press(app, HidNpadButton_Left);
    expect(app->config.captures == captures, "left changes it back");
    settle(app);
    menuTo(app, MENU_SRC_NETWORK);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_SETTINGS && app->settings_page == SETTINGS_PAGE_NETWORK,
           "Network folder opens its Settings page");
    render("menu_sources_network", app);
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_MENU && app->menu_page == MENU_PAGE_SOURCES &&
               app->menu_cursor == menuRow(app, MENU_SRC_NETWORK),
           "B comes back to Sources, on its row");
    expect(tap(app, HIT_MENU_ITEM, MENU_SRC_NETWORK) && app->overlay == OVERLAY_SETTINGS, "a tap opens it too");
    expect(tap(app, HIT_SETTINGS_BACK, 0) && app->overlay == OVERLAY_MENU && app->menu_page == MENU_PAGE_SOURCES,
           "and its Back pill comes back to Sources");
    menuTo(app, MENU_SRC_FOLDER);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_PICKER && !app->picker_copies, "Photos folder opens the folder picker");
    press(app, HidNpadButton_Minus);
    expect(app->overlay == OVERLAY_MENU && app->menu_page == MENU_PAGE_SOURCES, "its cancel comes back to Sources");
    press(app, HidNpadButton_B);
    expect(app->menu_page == MENU_PAGE_MAIN && app->menu_cursor == menuRow(app, MENU_SOURCES), "B: the first page");
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_NONE, "B again closes it");
}

void menuGroupScenes(App *app)
{
    favoritesGroup(app);
    sourcesGroup(app);
}
