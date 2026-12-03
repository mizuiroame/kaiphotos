// Settings kept on the card, the pages, the colors and the background.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "background.h"
#include "capture.h"
#include "check.h"
#include "config.h"
#include "fixtures.h"
#include "settings.h"
#include "theme.h"

#define FOLDER TMP_ROOT "/config"

static void put(const char *text)
{
    FILE *f = fopen(FOLDER "/settings.txt", "wb");
    fputs(text, f);
    fclose(f);
}

static void testConfig(void)
{
    Config c, d;
    if (system("rm -rf " FOLDER " && mkdir -p " TMP_ROOT) != 0)
        CHECK(false);
    configLoad(&c, FOLDER);
    CHECK(c.clock_24h && c.cache_mb == 512 && c.show_seconds == 5 && !c.library[0] && !c.show_gps);
    CHECK(c.update_check && c.update_checked == 0 && !c.update_tag[0] && c.captures == CAPTURES_EVERYWHERE);
    CHECK(!c.captures_memory);  // The console's memory: off until tried on the console.
    snprintf(c.library, sizeof(c.library), "sdmc:/photos/my trip = 2");
    c.accent = 3, c.order = 1, c.group = 2, c.grid_size = 0, c.show_seconds = 30, c.show_order = 1, c.show_transition = 1;
    c.show_landscape = c.show_gps = true, c.clock_24h = false, c.quality = 1, c.cache_mb = 1024;
    snprintf(c.language, sizeof(c.language), "es");
    snprintf(c.background, sizeof(c.background), "sea.jpg");
    c.captures = CAPTURES_OFF, c.captures_memory = true, c.update_check = false, c.update_checked = 1795365403;
    snprintf(c.update_tag, sizeof(c.update_tag), "v0.3.0");
    CHECK(configSave(&c, FOLDER));
    configLoad(&d, FOLDER);
    CHECK(memcmp(&c, &d, sizeof(c)) == 0);
    put("accent=99\norder=-4\ngroup=x\nshow_seconds=7\ncache_mb=300\nbackground=../x\nlanguage=a/b\nnoise\n=\n"
        "library=sdmc:/p\r\ngrid_size=2\nquality=999999999999999999999\n"
        "captures=7\nupdate_checked=-5\nupdate_tag=v1;reboot\n");
    configLoad(&d, FOLDER);
    CHECK(d.captures == CAPTURES_COUNT - 1 && d.update_checked == 0 && !d.update_tag[0] && d.update_check);
    CHECK(d.accent == THEME_ACCENT_COUNT - 1 && d.order == 0 && d.group == 0 && d.show_seconds == 5 && d.cache_mb == 256);
    CHECK(!d.background[0] && !d.language[0] && strcmp(d.library, "sdmc:/p") == 0 && d.grid_size == 2 && d.quality == 1);
    char *lines = malloc(70000);
    memset(lines, 'a', 69999);
    lines[69999] = '\0';
    put(lines);  // Too big: the defaults.
    free(lines);
    configLoad(&d, FOLDER);
    CHECK(d.cache_mb == 512);
    snprintf(c.library, sizeof(c.library), "sdmc:/a\norder=1");
    CHECK(configSave(&c, FOLDER));
    configLoad(&d, FOLDER);
    CHECK(!d.library[0]);  // A line break isn't kept.
    CHECK(configShowSecondsStep(30, 1) == 3 && configShowSecondsStep(3, -1) == 30 && configCacheStep(0, 1) == 128);
}

static void testPages(void)
{
    int seen[SETTING_COUNT] = {0};
    for (int page = 0; page < SETTINGS_PAGE_COUNT; page++) {
        SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
        int n = settingsPageRows((SettingsPage)page, rows);
        CHECK(n > 0 && n < SETTINGS_PAGE_MAX_ROWS && settingsPageTitle((SettingsPage)page)[0]);
        for (int i = 0; i < n; i++) {
            seen[rows[i]]++;
            CHECK(settingsRowLabel(rows[i])[0] && settingsRowHelp(rows[i])[0]);
        }
    }
    for (int i = 0; i < SETTING_COUNT; i++) {
        SettingsPage page;
        CHECK(seen[i] == 1);
        if (settingOpensPage((SettingRow)i, &page))
            CHECK((int)settingPageOpener(page) == i && !settingsRowEditable((SettingRow)i));
    }
    SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
    CHECK(settingsPageRows((SettingsPage)-1, rows) == 0 && settingsPageTitle(SETTINGS_PAGE_COUNT)[0] == '\0');
    CHECK(settingsRowLabel(SETTING_COUNT)[0] == '\0' && settingsRowHelp((SettingRow)-1)[0] == '\0');
    CHECK(settingsOrderName(99)[0] && settingsGroupName(1)[0] && settingsGridName(-1)[0] && settingsShowOrderName(1)[0] &&
          settingsTransitionName(0)[0] && settingsQualityName(1)[0] && settingsCapturesName(9)[0]);
    CHECK(settingsPageRows(SETTINGS_PAGE_LIBRARY, rows) > 3 && rows[1] == SETTING_COPY_FOLDER &&
          rows[2] == SETTING_CAPTURES && rows[3] == SETTING_CAPTURES_MEMORY &&
          settingsRowEditable(SETTING_CAPTURES_MEMORY) && !settingsRowEditable(SETTING_COPY_FOLDER));
    CHECK(settingsRowEditable(SETTING_CAPTURES) && settingsRowEditable(SETTING_UPDATE_AUTO) &&
          !settingsRowEditable(SETTING_UPDATE_NOW) && !settingsRowEditable(SETTING_CREDITS));
    CHECK(themeAccentColor(-1) == themeAccentColor(0) && themeAccentName(99)[0]);
}

static void testBackground(void)
{
    char names[8][BACKGROUND_NAME_MAX], command[700];
    snprintf(command, sizeof(command), "mkdir -p " FOLDER "/Backgrounds && cp %s/big.jpg %s/lossy.webp %s/not.txt " FOLDER
             "/Backgrounds/", fixtureFolder(), fixtureFolder(), fixtureFolder());
    CHECK(system(command) == 0);
    CHECK(backgroundList(FOLDER, names, 8) == 2 && strcmp(names[0], "big.jpg") == 0);
    CHECK(backgroundLoad(FOLDER, "big.jpg", BLUR_LOW) && backgroundPixels() && backgroundSetBlur(BLUR_OFF));
    CHECK(backgroundLoad(FOLDER, "lossy.webp", BLUR_HIGH) && backgroundPixels());
    CHECK(!backgroundLoad(FOLDER, "not.txt", 0) && !backgroundPixels());
    CHECK(!backgroundLoad(FOLDER, "../x.jpg", 0) && backgroundLoad(FOLDER, "", 0) && !backgroundSetBlur(1));
    CHECK(backgroundBlurName(99)[0] && backgroundList("", names, 8) == 0);
}

void testSettings(void)
{
    testConfig();
    testPages();
    testBackground();
}
