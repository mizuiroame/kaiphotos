// State of the application, shared by input handling (app*.c) and drawing (ui*.c).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "album.h"
#include "background.h"
#include "config.h"
#include "dav.h"
#include "favorites.h"
#include "gfx_tiles.h"
#include "gridlayout.h"
#include "imgload.h"
#include "kinetic.h"
#include "notice.h"
#include "photoindex.h"
#include "slideshow.h"
#include "sysinfo.h"
#include "timeline.h"
#include "touch.h"
#include "viewer.h"

#define CONFIG_FOLDER_MAX 512
#define GRID_X 32
#define GRID_W 1186
#define GRID_GAP 8
#define GRID_BOTTOM 656
#define GRID_TOP 72          // Where the grid starts under the header,
#define GRID_TOP_BAR 118     // or under a bar (an album's name, a folder's).
#define PICKER_MAX 256
#define PICKER_ROWS 8
#define SHOTS 3              // The photo shown, the one before and the one after.

typedef enum { VIEW_PHOTOS, VIEW_ALBUMS, VIEW_FAVORITES, VIEW_FOLDERS, VIEW_COUNT } ViewTab;

// A panel over the grid or the viewer; only it takes input.
typedef enum {
    OVERLAY_NONE,
    OVERLAY_WELCOME,   // The first run: where the photos are.
    OVERLAY_MENU,      // The + menu, or one of its pages (menu_page).
    OVERLAY_EXIT,
    OVERLAY_SETTINGS,
    OVERLAY_ABOUT,
    OVERLAY_PICKER,    // Choosing the photos' folder.
    OVERLAY_NEXTCLOUD, // Signing in to Nextcloud: its page as a QR code (app_nextcloud.c).
    OVERLAY_TRANSFER,  // Copying to the microSD or sending to the network folder (app_send.c).
    OVERLAY_SHARE,     // Sharing on the local network (app_share.c).
} Overlay;

// The + menu: its first page, a page for each group (opened by its row), and the exit question.
typedef enum {
    MENU_PAGE_MAIN, MENU_PAGE_VIEW, MENU_PAGE_SHOW, MENU_PAGE_FAVORITES, MENU_PAGE_SEND, MENU_PAGE_SOURCES,
    MENU_PAGE_EXIT, MENU_PAGE_COUNT
} MenuPage;
typedef enum {
    // The first page: the groups, by what's done most, then the app's own rows (docs/menus.md).
    MENU_VIEW, MENU_SHOW, MENU_FAVORITES, MENU_SEND, MENU_SOURCES, MENU_SETTINGS, MENU_EXIT,
    MENU_ORDER, MENU_GROUP, MENU_GRID,                                  // View.
    MENU_SHOW_THESE, MENU_SHOW_SHUFFLED, MENU_SHOW_FAVORITES,           // Slideshow.
    MENU_FAV_ADD, MENU_FAV_REMOVE, MENU_FAV_OPEN,                       // Favorites.
    MENU_SEND_WHAT, MENU_SEND_CARD, MENU_SEND_NETWORK, MENU_SEND_SHARE,  // Copy and share.
    MENU_RESCAN, MENU_SRC_FOLDER, MENU_SRC_CAPTURES, MENU_SRC_NETWORK,  // Sources.
    MENU_EXIT_YES, MENU_EXIT_NO,
    MENU_ITEM_COUNT,
} MenuItem;

// Which photos + > Copy and share copies, sends or shares.
typedef enum { SEND_THIS, SEND_THESE, SEND_FAVORITES, SEND_WHAT_COUNT } SendWhat;
#define MENU_MAX_ROWS 7

// A grid as it shows: what's in its cells, in order.
typedef struct {
    PhotoList list;        // Photos (after the albums or folders, if any),
    AlbumList albums;      // and the albums or folders before them.
    Grid grid;
    size_t cursor;         // A cell.
    int scroll, scroll_target;  // Pixels; it goes to its target smoothly.
    bool free;             // Left by a finger: it doesn't follow the cursor.
    bool built;
} GridView;

// A photo decoded for the viewer.
typedef struct {
    uint64_t key;          // photoKey, 0: none.
    uint32_t photo;        // The index's place.
    uint32_t ticket;       // While it's being loaded.
    TilePic *pic;
    ImgError error;
    bool loaded;           // It came (or failed).
    bool from_exif;        // pic is only the small thumbnail in the photo's data.
    bool has_exif;
    ExifInfo exif;
    ImgInfo info;
    uint32_t ms;           // How long it took to read and decode.
    uint32_t stamp;        // When it was last wanted.
} Shot;

typedef struct {
    bool open;
    GridView *from;        // The grid whose photos it goes through,
    size_t at;             // and the one shown.
    Shot shots[SHOTS + 1];
    View view;
    uint64_t view_key;     // The photo (and its turn) the view was set up for.
    int turn;              // Quarter turns by hand, for this photo.
    TilePic *detail;       // Zoomed in: the part on the screen, with all its detail.
    uint64_t detail_key;
    int detail_denom;
    uint32_t detail_ticket;
    int wanted_denom;      // What detail_ticket will bring.
    uint64_t still_ns;     // Since when the view hasn't moved.
    View last_view;
    bool bars, info;       // The bars, and the details panel.
    float slide;           // Framebuffer pixels the photo is off by: changing, or following a finger.
    bool dragging, pinched;
    int drag_axis;         // 0 not known, 1 across (changing photo), 2 a pan.
    Slideshow show;
    size_t fade_from;      // The photo the slideshow fades from (a position), while it does,
    uint64_t fade_ns;      // since then; 0: none.
    uint64_t last_tap_ns;  // For a double tap.
    float last_tap_x, last_tap_y;
    bool tap_waiting;      // A tap on the middle, that may become a double one.
} Viewer;

typedef struct {
    ViewTab view;
    GridView grids[VIEW_COUNT];
    GridView album;              // An open album's photos, over its tab.
    bool album_open;
    char album_path[PHOTO_PATH_MAX];
    char folder[PHOTO_PATH_MAX]; // Where the Folders tab is.
    Viewer viewer;

    PhotoIndex index;
    bool scanning, scanned_once;
    size_t scan_found;
    bool scan_asked;             // By hand: say what came of it.
    bool scan_again;             // Another folder was chosen while looking.
    bool library_missing;        // The folder can't be opened.
    Favorites favorites;

    Config config;
    char config_folder[CONFIG_FOLDER_MAX];
    Overlay overlay;
    Overlay picker_back;         // Where the folder picker goes back to.
    MenuPage menu_page;
    int menu_cursor;
    int settings_page, settings_cursor;
    int welcome_cursor;
    char backgrounds[BACKGROUND_MAX_IMAGES][BACKGROUND_NAME_MAX];
    size_t background_count;

    char picker_path[PHOTO_PATH_MAX];
    char (*picker_names)[128];   // The folders in it.
    int picker_count, picker_cursor;

    SysInfo sys;
    TouchTracker touch;
    Kinetic kinetic;
    bool swallow_tap;            // A press stopped a glide, or was held: its tap does nothing.
    uint64_t press_ns;
    bool held;                   // The finger stayed: its photo's star was changed.
    bool date_drag;              // A finger on the dates at the side.
    bool pinching, touch_held;   // Two fingers; and until all are up, nothing else.
    float pinch_distance, pinch_x, pinch_y;
    Notices notices;
    NoticeView notice_views[NOTICE_STACK + 1];
    int notice_count;
    uint64_t frame_ns;           // The last frame's time.
    bool keep_awake;             // A slideshow runs: main.c tells the console.
    unsigned update_seen;        // The update status last said (app_update.c).
    SendWhat send_what;          // + > Copy and share's photos (app_send.c).
    unsigned transfer_seen;      // The copying's end last said.
    bool picker_copies;          // The folder picker chooses the copies' folder, not the photos'.
    bool update_manual;          // Asked from Settings: "up to date" and failures are said.
    bool settings_from_menu;     // Settings' page opened from + > Sources: its Back goes there.
    bool quit;
} App;

// app.c
void appInit(App *app, const char *config_folder);
void appFree(App *app);
void appNotify(App *app, NoticeKind kind, const char *message, uint64_t now_ns);
void appToast(App *app, const char *message, uint64_t now_ns);
// Once per frame, before drawing.
void appUpdate(App *app, uint64_t now_ns);
void appHandleButtons(App *app, uint64_t pressed, uint64_t now_ns);
// Up to two fingers (count), in layout pixels.
void appHandleTouch(App *app, int count, const float *x, const float *y, uint64_t now_ns);
// What a tap at (x, y) does, against the last frame's targets. False if nothing is there.
bool appTap(App *app, int x, int y, uint64_t now_ns);
void appSetView(App *app, ViewTab view);
void appSaveConfig(App *app, uint64_t now_ns);
// Looks for photos. asked: by hand.
void appScan(App *app, bool asked, uint64_t now_ns);
// The photos' folder from now on.
void appUseLibrary(App *app, const char *folder, uint64_t now_ns);
void appToggleFavorite(App *app, uint32_t photo, uint64_t now_ns);
bool appIsFavorite(const App *app, uint32_t photo);

// app_grid.c
// The grid that shows now, made if it isn't yet.
GridView *appGrid(App *app);
int appGridTop(const App *app);
int appGridHeight(const App *app);
// The index, the order, the sizes or the favorites changed: every grid is made again, its cursor kept.
void appRebuildGrids(App *app);
// The photo in a cell, or -1 for an album's or folder's.
long appCellPhoto(const GridView *g, size_t cell);
void appGridMove(App *app, int dx, int dy);
void appGridMonth(App *app, int delta);
void appGridPage(App *app, int delta);
void appGridOpen(App *app, size_t cell, uint64_t now_ns);
void appGridCursorTo(App *app, size_t cell);
// Back: out of an album, or a folder up. False if there's nowhere to go.
bool appGridBack(App *app);
// A finger scrolls it by px. False at an end.
bool appGridScroll(App *app, int px);
void appGridStep(App *app, float seconds);
void appGridSize(App *app, int delta, uint64_t now_ns);
// The date bar at the side: its place (0 to 1) is dragged to.
void appGridDate(App *app, float share);
bool appHasDateBar(const App *app);

// app_viewer.c
void appViewerOpen(App *app, GridView *from, size_t at, uint64_t now_ns);
void appViewerClose(App *app);
// The photo shown (the index's place), or -1.
long appViewerPhoto(const App *app);
// The shot of the photo at position at, or NULL.
Shot *appViewerShot(App *app, size_t at);
void appViewerGo(App *app, int delta);
void appViewerUpdate(App *app, float seconds, uint64_t now_ns);
void appViewerButtons(App *app, uint64_t pressed, uint64_t now_ns);
// The sticks, -1 to 1 (down and right are positive), held this frame.
void appViewerSticks(App *app, float lx, float ly, float ry, float seconds);
void appViewerTouch(App *app, const TouchEvent *e, uint64_t now_ns);
void appViewerPinch(App *app, float factor, float x, float y, float dx, float dy);
bool appViewerTap(App *app, int kind, int arg, int x, int y, uint64_t now_ns);
// Starts or stops the slideshow.
void appShowToggle(App *app, uint64_t now_ns);
bool appShowFrom(App *app, GridView *from, size_t at, ShowOrder order, uint64_t now_ns);
// The turn a photo is drawn with: its own and the one by hand.
int appViewerOrientation(const App *app, uint32_t photo, bool shown);
// The pictures held are let go of (the index changed).
void appViewerDrop(App *app);

// app_menu.c: the + menu, the welcome and the folder picker.
void appOpenMenu(App *app);
// A page of it, with the cursor on item.
void appOpenMenuOn(App *app, MenuPage page, MenuItem item);
// A page's title: its group's name.
const char *appMenuTitle(MenuPage page);
int appMenuRows(const App *app, MenuItem rows[MENU_MAX_ROWS]);
const char *appMenuLabel(MenuItem item);
void appMenuValue(const App *app, MenuItem item, char *out, size_t size);
bool appMenuOpens(MenuItem item);     // Another page, or a panel.
bool appMenuIsChoice(MenuItem item);  // A value changed with left and right (and A, or a tap: the next one).
void appMenuChoose(App *app, MenuItem item, uint64_t now_ns);
// A tap on a row: the cursor goes there, and it's chosen.
void appMenuTap(App *app, MenuItem item, uint64_t now_ns);
void appMenuBack(App *app);
void appOpenPicker(App *app, Overlay back);
void appPickerOpen(App *app, int row);   // A folder of it; -1: the one above.
void appPickerUse(App *app, uint64_t now_ns);
void appPickerCancel(App *app);
void appWelcomeChoose(App *app, int row, uint64_t now_ns);
// The overlay's buttons (Settings' too).
void appHandleOverlay(App *app, uint64_t pressed, uint64_t now_ns);
// Out of a panel: a tap beside it.
void appOverlayOut(App *app);

// app_settings.c
void appStartLanguages(App *app);
void appUseLanguage(App *app);
void appOpenSettings(App *app);
// One of its pages, from + > Sources: Back goes back to the menu.
void appOpenSettingsPageFromMenu(App *app, int page);
void appSettingsBack(App *app);
void appSettingsButtons(App *app, uint64_t pressed, uint64_t now_ns);
void appChangeSetting(App *app, int row, int delta, uint64_t now_ns);
void appActivateSetting(App *app, int row, uint64_t now_ns);
void appSettingValue(const App *app, int row, char *out, size_t size);

// app_network.c: the network folder (dav.h). Start reads its account (before the first scan).
void appNetworkStart(App *app);
void appNetworkExit(void);
// Its Settings rows. False for another row.
bool appNetworkActivate(App *app, int row, uint64_t now_ns);
void appNetworkValue(int row, char *out, size_t size);
// Once per frame: a test's answer.
void appNetworkTick(App *app, uint64_t now_ns);
// After a scan: says if the folder couldn't be read.
void appNetworkScanMessage(App *app, uint64_t now_ns);

// Puts a new account in use (written, and looked in): Nextcloud's sign-in.
void appNetworkUse(App *app, const DavAccount *a, uint64_t now_ns);

// app_nextcloud.c: Settings > Network folder > Sign in to Nextcloud.
typedef enum { NC_PHASE_IDLE, NC_PHASE_STARTING, NC_PHASE_WAITING, NC_PHASE_DONE, NC_PHASE_FAILED } NcPhase;
// Types the server's address and starts; the panel opens.
void appNextcloudBegin(App *app, uint64_t now_ns);
void appNextcloudCancel(App *app);
// Where it is, and the page to open on the phone (once waiting).
NcPhase appNextcloudView(char *login, size_t size);
// Once per frame: the account once allowed, or why not.
void appNextcloudTick(App *app, uint64_t now_ns);
void appNextcloudExit(void);

// app_update.c: Settings > About's updates. Started with argv[0]; nothing
// touches the network before the first check (netInit, in updatefetch.c).
void appStartUpdates(App *app, const char *nro_path);
void appStopUpdates(void);
// Once per frame: says what a check or an install came to.
void appUpdatesTick(App *app, uint64_t now_ns);
// "Look for an update": looks, or installs what was found.
void appUpdatesActivate(App *app, uint64_t now_ns);
void appUpdatesToggle(App *app, uint64_t now_ns);
void appUpdatesValue(const App *app, char *out, size_t size);

// app_send.c: + > Copy and share, and copying to the microSD or sending to the network folder (transfer.h).
// Its page, from the menu or the viewer's button; the photo picked is chosen if there is one.
void appOpenSendPage(App *app);
void appSendWhatValue(const App *app, char *out, size_t size);
void appSendChangeWhat(App *app, int delta);
// Copy (MENU_SEND_CARD), send (MENU_SEND_NETWORK) or share (MENU_SEND_SHARE).
void appSendChoose(App *app, MenuItem item, uint64_t now_ns);
// What a row of the page does, for the line under it.
void appSendHelp(const App *app, MenuItem item, char *out, size_t size);
// Once per frame: the transfer's end is said, and the panel closes.
void appSendTick(App *app, uint64_t now_ns);
// The transfer panel's Stop.
void appSendStop(App *app);
// The copies' folder on the card: Settings', or KaiPhotos in the photos' folder.
void appCopyFolder(const App *app, char *out, size_t size);
// The folder picker, for the copies' folder (Settings > Library).
void appOpenCopyPicker(App *app);
// The photo picked: the viewer's, or the grid cursor's; -1 on an album or folder, or none.
long appPickedPhoto(const App *app);
// The photos the page would take now (index places, in *out to free); how many.
size_t appSendPhotos(App *app, uint32_t **out);
// At exit: stops a transfer.
void appSendExit(void);
// Share on the local network (app_share.c): its page, open only while it shares.
void appShareOpen(App *app, uint64_t now_ns);
void appShareTick(App *app, uint64_t now_ns);
void appShareClose(App *app);
void appShareExit(App *app);
// A photo the Favorites tab shows (app_grid.c).
bool appFavoriteShown(const App *app, const Photo *p);
