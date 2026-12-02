// The photo's details, at the right of the viewer.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "capsmem.h"
#include "civil.h"
#include "datetext.h"
#include "lang.h"
#include "ui.h"
#include "ui_common.h"
#include "ui_hit.h"
#include "util.h"

#define X 850
#define Y 76
#define W (GFX_WIDTH - X - 16)
#define H 576
#define PAD 24
#define LABEL_H 20
#define VALUE_H 25
#define ROW_GAP 6

typedef struct {
    int y;
} Column;

// A label and what it's of, on up to lines lines. Nothing for an empty value.
static void row(Column *c, const char *label, const char *value, int lines)
{
    if (!value[0] || c->y + LABEL_H + VALUE_H > Y + H)
        return;
    fontDraw(FONT_REGULAR, 15, X + PAD, c->y, label, COLOR_DIM);
    int n = uiDrawWrapped(FONT_BOLD, 18, X + PAD, c->y + LABEL_H, W - 2 * PAD, VALUE_H, lines, value, COLOR_TEXT);
    c->y += LABEL_H + n * VALUE_H + ROW_GAP;
}

static void dateRow(Column *c, const App *app, const Photo *p)
{
    char day[96], clock[16], text[192] = "";
    if (p->taken != PHOTO_NO_DATE) {
        Civil t = civilFrom(p->taken);
        dateDay(day, sizeof(day), p->taken);
        utilFormatClock(clock, sizeof(clock), t.hour, t.minute, app->config.clock_24h);
        snprintf(text, sizeof(text), "%s, %s", day, clock);
    }
    const char *label = p->date_source == DATE_EXIF   ? T("Taken")
                        : p->date_source == DATE_NAME ? T("Date in its name")
                                                      : T("Date of the file");
    row(c, label, text, 2);
}

static void cameraRow(Column *c, const ExifInfo *e)
{
    char text[EXIF_TEXT_MAX * 2 + 4] = "";
    bool repeated = e->make[0] && strncmp(e->model, e->make, strlen(e->make)) == 0;
    if (e->model[0] && e->make[0] && !repeated)
        snprintf(text, sizeof(text), "%s %s", e->make, e->model);
    else
        snprintf(text, sizeof(text), "%s", e->model[0] ? e->model : e->make);
    row(c, T("Camera"), text, 2);
    row(c, T("Lens"), e->lens, 2);
}

static void exposureRow(Column *c, const ExifInfo *e)
{
    char parts[4][32] = {"", "", "", ""}, text[160] = "";
    if (e->exposure > 0 && e->exposure < 0.4)
        snprintf(parts[0], sizeof(parts[0]), "1/%.0f s", 1.0 / e->exposure);
    else if (e->exposure > 0 && e->exposure < 100000)
        snprintf(parts[0], sizeof(parts[0]), "%.3g s", e->exposure);
    if (e->f_number > 0 && e->f_number < 1000)
        snprintf(parts[1], sizeof(parts[1]), "f/%.1f", e->f_number);
    if (e->iso)
        snprintf(parts[2], sizeof(parts[2]), "ISO %u", e->iso);
    if (e->focal_mm > 0 && e->focal_mm < 100000)
        snprintf(parts[3], sizeof(parts[3]), "%.3g mm", e->focal_mm);
    size_t n = 0;
    for (int i = 0; i < 4; i++)
        if (parts[i][0])
            n += (size_t)snprintf(text + n, sizeof(text) - n, "%s%s", n ? "  \xC2\xB7  " : "", parts[i]);
    row(c, T("Exposure"), text, 2);
}

static void sizeRow(Column *c, const Photo *p)
{
    char text[128];
    int w, h;
    photoUprightSize(p, &w, &h);
    double megapixels = (double)w * h / 1e6, bytes = (double)p->size / (1024.0 * 1024.0);
    if (w > 0)
        snprintf(text, sizeof(text), "%d \xC3\x97 %d  \xC2\xB7  %.1f MP  \xC2\xB7  %.1f MB  \xC2\xB7  %s", w, h,
                 megapixels, bytes, imgTypeName((ImgType)p->type));
    else
        snprintf(text, sizeof(text), "%.1f MB", bytes);
    row(c, T("Photo"), text, 2);
}

static void placeRow(Column *c, const App *app, const ExifInfo *e)
{
    char text[96];
    if (!e->has_gps)
        return;
    if (!app->config.show_gps) {
        row(c, T("Place"), T("Hidden (Settings, Display)"), 2);
        return;
    }
    snprintf(text, sizeof(text), "%.5f\xC2\xB0 %c, %.5f\xC2\xB0 %c", fabs(e->latitude), e->latitude < 0 ? 'S' : 'N',
             fabs(e->longitude), e->longitude < 0 ? 'W' : 'E');
    row(c, T("Place"), text, 1);
}

void uiDrawInfo(const App *app, const Photo *p, const Shot *shot)
{
    char folder[PHOTO_PATH_MAX], text[96];
    Column c = {Y + 58};
    gfxFillRoundRect(X, Y, W, H, 16, COLOR_SURFACE);
    uiHitAdd(X, Y, W, H, HIT_BLOCK, 0);
    fontDraw(FONT_BOLD, 23, X + PAD, Y + 18, T("Details"), COLOR_TEXT);
    int cross = X + W - 36;
    gfxLine((float)cross - 8, Y + 26, (float)cross + 8, Y + 42, 3.0f, COLOR_DIM);
    gfxLine((float)cross - 8, Y + 42, (float)cross + 8, Y + 26, 3.0f, COLOR_DIM);
    uiHitAdd(cross - 30, Y, 66, 62, HIT_PHOTO_INFO, 0);
    dateRow(&c, app, p);
    if (capsMemShownName(p->path, text, sizeof(text))) {  // In the console's memory: no folder of its own.
        row(&c, T("Name"), text, 2);
        row(&c, T("Folder"), T("Console memory"), 2);
    } else {
        row(&c, T("Name"), photoName(p->path), 2);
        photoFolder(p->path, folder, sizeof(folder));
        if (strncmp(folder, "dav:", 4) == 0) {  // The network folder's: "Network folder/Trips".
            char shown[sizeof(folder) + 64];
            snprintf(shown, sizeof(shown), "%s%s", T("Network folder"), folder + 4);
            row(&c, T("Folder"), shown, 2);
        } else {
            row(&c, T("Folder"), folder, 2);
        }
    }
    sizeRow(&c, p);
    if (shot && shot->loaded && shot->error == IMG_OK) {
        snprintf(text, sizeof(text), T("%d ms"), (int)shot->ms);
        row(&c, T("Read and decoded in"), text, 1);
    }
    if (shot && shot->has_exif) {
        cameraRow(&c, &shot->exif);
        exposureRow(&c, &shot->exif);
        placeRow(&c, app, &shot->exif);
    }
}
