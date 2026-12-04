// Every control drawn has a button path too: the buttons that do what a tap
// on it does, from the same state, and their badge on the screen (in the help
// line, or on the control). Each target is tapped in one child process and
// reached by buttons in another; what came of both must be the same.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "buttons.h"
#include "preview.h"
#include "settings.h"
#include "stubs.h"
#include "ui_buttons.h"

#define PATH_MAX_PRESSES 600
#define AFTER_FRAMES 30   // Long enough for a single tap on the photo to become one.
#define FRAME_NS 16666667ull
#define THREAD_WAIT_US 60000

typedef struct {
    uint64_t presses[PATH_MAX_PRESSES];
    int count;
    const char *badges[3];  // One of them must be drawn; none listed: none needed.
    bool same;              // What came of it must be the same as the tap's.
} Path;

Snapshot snapshot(App *app)
{
    static Snapshot s;
    memset(&s, 0, sizeof(s));
    s.view = app->view, s.overlay = app->overlay, s.menu_page = app->menu_page, s.menu_cursor = app->menu_cursor;
    s.settings_page = app->settings_page, s.settings_cursor = app->settings_cursor, s.welcome = app->welcome_cursor;
    s.picker_cursor = app->picker_cursor, s.quit = app->quit, s.calls = g_stub_calls, s.album = app->album_open;
    s.scroll = app->grids[app->view].scroll, s.cursor = (int)app->grids[app->view].cursor;
    s.turn = app->viewer.turn, s.show = app->viewer.show.running, s.info = app->viewer.info, s.bars = app->viewer.bars;
    s.tap_waiting = app->viewer.tap_waiting, s.at = app->viewer.at, s.open = app->viewer.open;
    s.favorites = app->favorites.count, s.scanning = app->scan_asked;
    s.send = app->send_what, s.stopping = g_stub_transfer.stopping, s.copies = app->picker_copies;
    s.config = app->config;
    for (int i = 0; i < app->notices.count; i++)
        s.notices += app->notices.items[i].length_ns + app->notices.items[i].id * 7;
    snprintf(s.picker, sizeof(s.picker), "%s", app->picker_path);
    snprintf(s.folder, sizeof(s.folder), "%s", app->folder);
    return s;
}

// What came of an action, without where things only moved to on the way.
static Snapshot outcome(App *app)
{
    Snapshot s = snapshot(app);
    s.scroll = s.cursor = s.tap_waiting = 0;
    if (s.overlay != OVERLAY_MENU && s.overlay != OVERLAY_EXIT)
        s.menu_cursor = 0;
    if (s.overlay != OVERLAY_SETTINGS)
        s.settings_cursor = 0;
    if (s.overlay != OVERLAY_PICKER)
        s.picker_cursor = 0;
    if (s.overlay != OVERLAY_WELCOME)
        s.welcome = 0;
    if (!s.open)
        s.info = 0;  // The details' panel only matters in the viewer.
    return s;
}

static void add(Path *p, uint64_t button, int times)
{
    for (int i = 0; i < times && p->count < PATH_MAX_PRESSES; i++)
        p->presses[p->count++] = button;
}

static void badges(Path *p, const char *a, const char *b, const char *c)
{
    p->badges[0] = a, p->badges[1] = b, p->badges[2] = c;
}

// Down from one row to another of a list of count rows that wraps.
static void moveDown(Path *p, int from, int to, int count)
{
    if (count > 0)
        add(p, HidNpadButton_Down, ((to - from) % count + count) % count);
}

// One button, shown with this badge.
static bool one(Path *p, uint64_t button, const char *badge)
{
    add(p, button, 1);
    badges(p, badge, NULL, NULL);
    return true;
}

static bool menuPath(const App *app, int item, Path *p)
{
    MenuItem rows[MENU_MAX_ROWS];
    int n = appMenuRows(app, rows);
    char value[128];
    appMenuValue(app, (MenuItem)item, value, sizeof(value));
    for (int i = 0; i < n; i++)
        if ((int)rows[i] == item) {
            moveDown(p, app->menu_cursor, i, n);
            if (value[0])  // A choice: a tap takes the next one, as right does.
                return one(p, HidNpadButton_Right, "<>");
            return one(p, HidNpadButton_A, "A");
        }
    return false;
}

// To a row of the Settings page shown; false if it isn't on it.
static bool settingRowPath(const App *app, int row, Path *p)
{
    SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
    int n = settingsPageRows((SettingsPage)app->settings_page, rows), from = -1, to = -1;
    for (int i = 0; i < n; i++) {
        if ((int)rows[i] == app->settings_cursor)
            from = i;
        if ((int)rows[i] == row)
            to = i;
    }
    if (to < 0)
        return false;
    moveDown(p, from < 0 ? 0 : from, to, n);
    return true;
}

static bool settingPath(const App *app, int row, Path *p)
{
    bool again = app->settings_cursor == row;
    if (!settingRowPath(app, row, p))
        return false;
    if (again || !settingsRowEditable((SettingRow)row)) {
        add(p, HidNpadButton_A, 1);
        badges(p, "A", NULL, NULL);
    } else {
        badges(p, "^v", NULL, NULL);
    }
    return true;
}

static bool stepPath(const App *app, int arg, Path *p)
{
    if (!settingRowPath(app, arg / 2, p) || !settingsRowEditable((SettingRow)(arg / 2)))
        return false;
    add(p, arg % 2 ? HidNpadButton_Right : HidNpadButton_Left, 1);
    badges(p, "<>", NULL, NULL);
    return true;
}

static bool cellPath(const App *app, size_t cell, Path *p)
{
    const GridView *g = app->view == VIEW_ALBUMS && app->album_open ? &app->album : &app->grids[app->view];
    if (cell >= g->grid.count)
        return false;
    if (cell > g->cursor)
        add(p, HidNpadButton_Right, (int)(cell - g->cursor));
    else
        add(p, HidNpadButton_Left, (int)(g->cursor - cell));
    add(p, HidNpadButton_A, 1);
    badges(p, "A", NULL, NULL);
    return true;
}

static bool pickerPath(const App *app, int row, Path *p)
{
    int first = strcmp(app->picker_path, "sdmc:/") != 0 ? -1 : 0;
    if (row < first || row >= app->picker_count)
        return false;
    moveDown(p, app->picker_cursor - first, row - first, app->picker_count - first);
    add(p, HidNpadButton_A, 1);
    badges(p, "A", NULL, NULL);
    return true;
}

// The buttons for a tap on r. False: there are none. No presses: none needed (said why).
static bool pathFor(const App *app, const HitRegion *r, Path *p)
{
    memset(p, 0, sizeof(*p));
    p->same = true;
    switch (r->kind) {
    case HIT_OVERLAY_OUT:  // Beside a panel: B closes it, a page at a time.
    case HIT_NOTICE:       // Notices go by themselves.
        return true;
    case HIT_DATES:  // Somewhere in time: L and R go a month at a time.
        p->same = false;
        return app->view == VIEW_PHOTOS && app->config.order != ORDER_NAME && one(p, HidNpadButton_R, "L");
    case HIT_TAB:
        add(p, HidNpadButton_ZR, ((r->arg - (int)app->view) % VIEW_COUNT + VIEW_COUNT) % VIEW_COUNT);
        badges(p, "ZR", "R", NULL);
        return true;
    case HIT_CELL: return cellPath(app, (size_t)r->arg, p);
    case HIT_MENU_ITEM: return menuPath(app, r->arg, p);
    case HIT_SETTING: return settingPath(app, r->arg, p);
    case HIT_SETTING_STEP: return stepPath(app, r->arg, p);
    case HIT_WELCOME:
        add(p, HidNpadButton_Down, r->arg != app->welcome_cursor);
        return one(p, HidNpadButton_A, "A");
    case HIT_PICKER_ROW: return pickerPath(app, r->arg, p);
    case HIT_GRID_SIZE: return one(p, HidNpadButton_Minus, "-");
    case HIT_RETRY: return one(p, HidNpadButton_A, "A");
    case HIT_CHOOSE_FOLDER: return one(p, HidNpadButton_X, "X");
    case HIT_MENU_BUTTON: return one(p, HidNpadButton_Plus, "+");
    case HIT_PICKER_USE: return one(p, HidNpadButton_Y, "Y");
    case HIT_PICKER_CANCEL: return one(p, HidNpadButton_Minus, "-");
    case HIT_BACK:
    case HIT_MENU_BACK:
    case HIT_SETTINGS_BACK:
    case HIT_TRANSFER_STOP:
    case HIT_SHARE_STOP: return one(p, HidNpadButton_B, "B");
    case HIT_PHOTO_BACK:  // B closes the details first.
        add(p, HidNpadButton_B, app->viewer.info);
        return one(p, HidNpadButton_B, "B");
    case HIT_PHOTO: return one(p, HidNpadButton_Minus, "-");
    case HIT_PHOTO_PREV: return one(p, HidNpadButton_Left, "<>");
    case HIT_PHOTO_NEXT: return one(p, HidNpadButton_Right, "<>");
    case HIT_PHOTO_STAR: return one(p, HidNpadButton_Y, "Y");
    case HIT_PHOTO_INFO: return one(p, HidNpadButton_X, "X");
    case HIT_PHOTO_TURN: return one(p, HidNpadButton_StickR, "RS");
    case HIT_PHOTO_SHOW: return one(p, HidNpadButton_ZR, "ZR");
    case HIT_PHOTO_SEND: return one(p, HidNpadButton_ZL, "ZL");
    case HIT_SHOW_PAUSE:  // The slideshow shows no buttons; B stops it, as A and ZR do.
        add(p, HidNpadButton_B, 1);
        return true;
    default: return false;
    }
}

// Runs in a child: the tap (or the buttons), then time to the same end; writes what came of it.
// Both ways end at the same time (span frames on), so what times out (a notice) times out in both.
static void runChild(App *app, int fd, int x, int y, const Path *p, int span)
{
    uint64_t now = g_now, end = g_now + (uint64_t)(span + AFTER_FRAMES) * FRAME_NS + FRAME_NS;
    if (!p) {
        appTap(app, x, y, now += FRAME_NS);
        appUpdate(app, now);
    }
    for (int i = 0; p && i < p->count; i++) {
        appHandleButtons(app, p->presses[i], now += FRAME_NS);
        appUpdate(app, now);
    }
    usleep(THREAD_WAIT_US);  // What either started on a thread (a connection's test) has answered.
    while (now < end)
        appUpdate(app, now += FRAME_NS);
    Snapshot s = outcome(app);
    const char *at = (const char *)&s;
    for (size_t left = sizeof(s); left;) {
        ssize_t n = write(fd, at, left);
        if (n <= 0)
            break;
        at += n, left -= (size_t)n;
    }
    _exit(0);
}

static bool runBoth(App *app, int x, int y, const Path *p, int span, Snapshot *out)
{
    int fds[2];
    if (pipe(fds) != 0)
        return false;
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        runChild(app, fds[1], x, y, p, span);
    }
    close(fds[1]);
    char *at = (char *)out;
    size_t got = 0;
    for (ssize_t n; got < sizeof(*out) && (n = read(fds[0], at + got, sizeof(*out) - got)) > 0;)
        got += (size_t)n;
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    return got == sizeof(*out) && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool badgeShown(const App *app, const Path *p)
{
    // - hid the viewer's bars, and the same - shows them again, with their buttons.
    if (!p->badges[0] || (app->viewer.open && !app->viewer.bars && app->overlay == OVERLAY_NONE))
        return true;
    for (int i = 0; i < 3 && p->badges[i]; i++)
        if (uiButtonSeen(p->badges[i]))
            return true;
    return false;
}

static int g_path_problems;

static void pathProblem(const char *scene, const HitRegion *r, const char *what)
{
    printf("BUTTONS: %s: target kind %d (%d) at %d,%d %dx%d %s\n", scene, r->kind, r->arg, r->x, r->y, r->w, r->h,
           what);
    g_path_problems++;
}

int checkButtonPath(const char *scene, App *app, const HitRegion *r, int x, int y)
{
    static Path p;
    static Snapshot tapped, pressed;
    g_path_problems = 0;
    if (!pathFor(app, r, &p)) {
        pathProblem(scene, r, "has no button path");
        return g_path_problems;
    }
    if (!badgeShown(app, &p))
        pathProblem(scene, r, "has a button path, but its button isn't shown");
    if (!p.count || !p.same)
        return g_path_problems;
    if (!runBoth(app, x, y, NULL, p.count, &tapped) || !runBoth(app, x, y, &p, p.count, &pressed))
        pathProblem(scene, r, "could not be tried");
    else if (memcmp(&tapped, &pressed, sizeof(tapped)) != 0)
        pathProblem(scene, r, "does something else by buttons than by touch");
    return g_path_problems;
}
