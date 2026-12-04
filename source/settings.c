#include "settings.h"

#include <stddef.h>

#include "capture.h"
#include "config.h"
#include "lang.h"
#include "slideshow.h"
#include "timeline.h"

static const char *const ROW_LABELS[SETTING_COUNT] = {
    N_("Library"), N_("Slideshow"), N_("Display"), N_("About"),
    N_("Photos folder"), N_("Copies on the microSD"), N_("Console captures"), N_("Captures in the console's memory"), N_("Look for photos again"), N_("Thumbnails kept, at most"),
    N_("Clear the thumbnails"),
    N_("Network folder"), N_("Address"), N_("User and password"), N_("Sign in to Nextcloud"),
    N_("Test the connection"),
    N_("Servers that don't sign (SMB)"), N_("Forget the network folder"),
    N_("Time for each photo"), N_("Order of the slideshow"), N_("Transition"), N_("Only wide photos"),
    N_("Language"), N_("Accent color"), N_("Background"), N_("Background blur"), N_("Clock"), N_("Photo quality"),
    N_("Show where photos were taken"), N_("Credits and licenses"), N_("Check once a day"), N_("Look for an update"),
};
// Each page's rows, ended by SETTING_COUNT.
static const SettingRow PAGE_ROWS[SETTINGS_PAGE_COUNT][SETTINGS_PAGE_MAX_ROWS] = {
    {SETTING_OPEN_LIBRARY, SETTING_OPEN_NETWORK, SETTING_OPEN_SHOW, SETTING_OPEN_DISPLAY, SETTING_ABOUT, SETTING_COUNT},
    {SETTING_FOLDER, SETTING_COPY_FOLDER, SETTING_CAPTURES, SETTING_CAPTURES_MEMORY, SETTING_RESCAN, SETTING_CACHE_LIMIT, SETTING_CACHE_CLEAR, SETTING_COUNT},
    {SETTING_SHOW_SECONDS, SETTING_SHOW_ORDER, SETTING_SHOW_TRANSITION, SETTING_SHOW_LANDSCAPE, SETTING_COUNT},
    {SETTING_LANGUAGE, SETTING_ACCENT, SETTING_BACKGROUND, SETTING_BLUR, SETTING_CLOCK, SETTING_QUALITY, SETTING_GPS,
     SETTING_COUNT},
    {SETTING_CREDITS, SETTING_UPDATE_AUTO, SETTING_UPDATE_NOW, SETTING_COUNT},
    {SETTING_NET_ADDRESS, SETTING_NET_ACCOUNT, SETTING_NET_NEXTCLOUD, SETTING_NET_UNSIGNED, SETTING_NET_TEST,
     SETTING_NET_FORGET, SETTING_COUNT},
};
static const char *const PAGE_TITLES[SETTINGS_PAGE_COUNT] = {N_("Settings"), N_("Library"), N_("Slideshow"),
                                                              N_("Display"), N_("About"),
                                                              N_("Network folder")};

int settingsPageRows(SettingsPage page, SettingRow rows[SETTINGS_PAGE_MAX_ROWS])
{
    int n = 0;
    if ((int)page < 0 || page >= SETTINGS_PAGE_COUNT)
        return 0;
    while (n < SETTINGS_PAGE_MAX_ROWS && PAGE_ROWS[page][n] != SETTING_COUNT) {
        rows[n] = PAGE_ROWS[page][n];
        n++;
    }
    return n;
}

const char *settingsPageTitle(SettingsPage page)
{
    return (int)page >= 0 && page < SETTINGS_PAGE_COUNT ? T(PAGE_TITLES[page]) : "";
}

bool settingOpensPage(SettingRow row, SettingsPage *page)
{
    switch (row) {
    case SETTING_OPEN_LIBRARY: *page = SETTINGS_PAGE_LIBRARY; return true;
    case SETTING_OPEN_SHOW: *page = SETTINGS_PAGE_SHOW; return true;
    case SETTING_OPEN_DISPLAY: *page = SETTINGS_PAGE_DISPLAY; return true;
    case SETTING_ABOUT: *page = SETTINGS_PAGE_ABOUT; return true;
    case SETTING_OPEN_NETWORK: *page = SETTINGS_PAGE_NETWORK; return true;
    default: return false;
    }
}

SettingRow settingPageOpener(SettingsPage page)
{
    return page == SETTINGS_PAGE_DISPLAY ? SETTING_OPEN_DISPLAY
           : page == SETTINGS_PAGE_SHOW  ? SETTING_OPEN_SHOW
           : page == SETTINGS_PAGE_ABOUT ? SETTING_ABOUT
           : page == SETTINGS_PAGE_NETWORK ? SETTING_OPEN_NETWORK
                                         : SETTING_OPEN_LIBRARY;
}

const char *settingsRowLabel(SettingRow row)
{
    return (int)row >= 0 && row < SETTING_COUNT ? T(ROW_LABELS[row]) : "";
}

const char *settingsRowHelp(SettingRow row)
{
    static const char *const HELP[SETTING_COUNT] = {
        N_("The photos' folder, and the thumbnails kept on the card."),
        N_("How long each photo stays, their order, and how one follows another."),
        N_("Language, colors, background, clock, and how photos are shown."),
        N_("Version, credits and licenses, and updates."),
        N_("Where KaiPhotos looks for photos: this folder of the microSD and the ones inside it. Nothing in it is ever "
           "changed: copies you make are new files."),
        N_("Where + > Copy and share puts copies of photos from the console's memory or the network folder, as new "
           "files. At first the folder KaiPhotos in the photos' folder, so the copies show here too."),
        N_("Screenshots the console saved on the microSD (Nintendo/Album): in Photos and as their own album, only "
           "as the album, or not looked for. Videos aren't shown."),
        N_("Also the screenshots kept in the console's memory, read through the system's album service. Off at "
           "first: no other Kai app asks that service, and if the console stops responding it has to be restarted."),
        N_("Looks for new, changed and removed photos. Photos already known aren't read again."),
        N_("Small copies of your photos (the network folder's too), not encrypted, in KaiPhotos' own folder, so "
           "the grids come quickly. Over this, the ones used least go."),
        N_("Removes the small copies from the card. Your photos stay as they are."),
        N_("Photos on a computer or a NAS of your home network: a shared folder (SMB) or WebDAV, such as "
           "Nextcloud's. KaiPhotos only writes there when you send photos: new files in its folder KaiPhotos."),
        N_("smb://PC/Photos for a Windows shared folder or Samba, or a WebDAV folder's address. Its photos join "
           "Photos and Albums; nothing in it is ever changed or removed."),
        N_("If the folder asks for them. A shared folder's password is kept as its hash; a WebDAV one only "
           "encoded: use a user that can only read."),
        N_("Type your Nextcloud's address, then open the code on your phone and allow KaiPhotos. Only an app "
           "password is kept, which Nextcloud can revoke."),
        N_("Asks the folder what's at its top, and says what it answered."),
        N_("Shared folders: also a server that doesn't sign the connection, as some old NAS. Off is safer."),
        N_("Forgets the address, the user and the password, and removes its photos' thumbnails from the card."),
        N_("How long each photo stays on the screen."),
        N_("As the photos are shown, or shuffled."),
        N_("How a photo gives way to the next."),
        N_("The slideshow leaves out photos higher than they are wide."),
        N_("The language KaiPhotos is shown in. More can be added as files in the lang folder of KaiPhotos' config "
           "folder."),
        N_("Highlights and buttons."),
        N_("JPEG, PNG or WebP images in the Backgrounds folder of KaiPhotos' config folder, darkened so text stays "
           "readable."),
        N_("How soft the background image is."),
        N_("The clock at the top right."),
        N_("Screen: photos are read at the screen's size. Best: bigger, for a sharper start of a zoom; it takes "
           "longer and more memory. Zoomed in, photos show all their detail either way."),
        N_("Adds the photo's coordinates to its details (X), if it has them. They're read when you look, and never "
           "kept or sent."),
        N_("Who made KaiPhotos, and the licenses of what it uses."),
        N_("Asks GitHub for the latest version at most once a day, with nothing about you or your photos."),
        N_("Asks GitHub now. When a new version is out, A installs it here, or Brewstore updates it."),
    };
    return (int)row >= 0 && row < SETTING_COUNT ? T(HELP[row]) : "";
}

bool settingsRowEditable(SettingRow row)
{
    return row == SETTING_CACHE_LIMIT || row == SETTING_CAPTURES || row == SETTING_CAPTURES_MEMORY ||
           row == SETTING_UPDATE_AUTO || row == SETTING_NET_UNSIGNED ||
           (row >= SETTING_SHOW_SECONDS && row <= SETTING_GPS);
}

static const char *nameOf(const char *const *names, int count, int value)
{
    return T(names[value >= 0 && value < count ? value : 0]);
}

const char *settingsOrderName(int order)
{
    static const char *const NAMES[ORDER_COUNT] = {N_("Newest first"), N_("Oldest first"), N_("By name")};
    return nameOf(NAMES, ORDER_COUNT, order);
}

const char *settingsGroupName(int group)
{
    static const char *const NAMES[GROUP_COUNT] = {N_("By month"), N_("By day"), N_("Not grouped")};
    return nameOf(NAMES, GROUP_COUNT, group);
}

const char *settingsGridName(int size)
{
    static const char *const NAMES[3] = {N_("Small"), N_("Medium"), N_("Large")};
    return nameOf(NAMES, 3, size);
}

const char *settingsShowOrderName(int order)
{
    static const char *const NAMES[SHOW_ORDER_COUNT] = {N_("In order"), N_("Shuffled")};
    return nameOf(NAMES, SHOW_ORDER_COUNT, order);
}

const char *settingsTransitionName(int transition)
{
    static const char *const NAMES[SHOW_TRANSITION_COUNT] = {N_("Fade"), N_("Cut")};
    return nameOf(NAMES, SHOW_TRANSITION_COUNT, transition);
}

const char *settingsQualityName(int quality)
{
    static const char *const NAMES[QUALITY_COUNT] = {N_("Screen"), N_("Best")};
    return nameOf(NAMES, QUALITY_COUNT, quality);
}

const char *settingsCapturesName(int captures)
{
    static const char *const NAMES[CAPTURES_COUNT] = {N_("In Photos and Albums"), N_("Album only"), N_("Off")};
    return nameOf(NAMES, CAPTURES_COUNT, captures);
}
