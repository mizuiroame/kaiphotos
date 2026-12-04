// The viewer: the photo and its neighbours, the bars, and the slideshow.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "capsmem.h"
#include "datetext.h"
#include "gfx_tiles.h"
#include "lang.h"
#include "thumbs.h"
#include "ui.h"
#include "ui_buttons.h"
#include "ui_common.h"
#include "ui_hit.h"

#define BAR_H 64
#define SIDE_W 150          // Where a tap goes to the photo before, or after.
#define PILL_H 40           // The top bar's buttons,
#define ICON_W 28           // their icons' room,
#define BUTTON_GAP 8        // and the space between them.
#define SPIN_PER_S 5.0f
#define INFO_X 860

typedef struct {
    View view;
    int orientation;
    const Photo *photo;
    const Shot *shot;
    float dx;
    unsigned alpha;
} Drawn;

// A photo that isn't the one shown, at fit.
static void otherView(App *app, uint32_t photo, View *view)
{
    const Photo *p = &app->index.items[photo];
    int w, h;
    photoUprightSize(p, &w, &h);
    viewStart(view, w > 0 ? (float)w : 1600.0f, h > 0 ? (float)h : 900.0f, gfxDetail());
}

// Its thumbnail, until it comes: the middle of the photo, blurred by its size.
static void drawPlaceholder(const Drawn *d)
{
    Thumb t = thumbsGet(d->photo, 0);
    if (t.state != THUMB_READY || d->photo->w <= 0)
        return;
    float side = fminf(d->view.w, d->view.h), x0, y0, x1, y1, uv[8];
    viewToScreen(&d->view, (d->view.w - side) / 2, (d->view.h - side) / 2, &x0, &y0);
    viewToScreen(&d->view, (d->view.w + side) / 2, (d->view.h + side) / 2, &x1, &y1);
    tileCorners(d->orientation, 1.0f, 1.0f, 0, 0, 1, 1, uv);
    gfxDrawTexture(t.texture, x0 + d->dx, y0, x1 + d->dx, y1, uv, 0, d->alpha);
}

static void drawSpinner(float cx, float cy, uint64_t now_ns)
{
    float a = (float)(now_ns % 6283185307ull) / 1e9f * SPIN_PER_S;
    gfxArc(cx, cy, 22.0f, 4.0f, a, a + 4.2f, COLOR_ACCENT);
}

static void drawError(const Drawn *d, const char *text)
{
    int cx = GFX_WIDTH / 2 + (int)(d->dx / GFX_SCALE);
    int y = d->shot->from_exif ? GFX_HEIGHT - 190 : GFX_HEIGHT / 2 - 10;
    if (!d->shot->from_exif)
        uiDrawPictureIcon((float)cx, (float)y - 60.0f, 100.0f, COLOR_FAINT);
    if (d->shot->from_exif)
        gfxBlendRect(cx - 400, y - 10, 800, 72, GFX_RGB(0, 0, 0), 170);
    uiDrawWrappedCentered(FONT_BOLD, 22, cx, y, 760, 30, 2, text, COLOR_TEXT);
    if (d->shot->from_exif)
        uiDrawWrappedCentered(FONT_REGULAR, 17, cx, y + 30, 760, 24, 1,
                              T("This is the small preview kept inside it."), COLOR_DIM);
}

static void drawPicture(const Drawn *d, uint64_t now_ns)
{
    const Shot *s = d->shot;
    bool ready = s && s->pic && tilePicReady(s->pic);
    if (!ready && !(s && s->loaded && !s->pic))
        drawPlaceholder(d);
    if (s && s->pic)
        tilePicDraw(s->pic, &d->view, d->photo->w, d->photo->h, d->orientation, d->dx, d->alpha);
    if (s && s->loaded && s->error != IMG_OK)
        drawError(d, uiPhotoErrorText(s->error, s->info.type));
    else if (!s || !s->loaded)
        drawSpinner((GFX_WIDTH / 2.0f) + d->dx / GFX_SCALE, GFX_HEIGHT / 2.0f, now_ns);
}

static Drawn drawnAt(App *app, size_t at, float dx)
{
    Viewer *v = &app->viewer;
    uint32_t photo = v->from->list.photos[at];
    Drawn d = {.photo = &app->index.items[photo], .shot = appViewerShot(app, at), .dx = dx, .alpha = 255};
    d.orientation = appViewerOrientation(app, photo, at == v->at);
    if (at == v->at)
        d.view = v->view;
    else
        otherView(app, photo, &d.view);
    return d;
}

// The small preview stretched over its photo: its own pixels are all it shows.
static void drawShown(App *app, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    size_t count = v->from->list.count;
    if (v->slide > 0 && v->at > 0) {
        Drawn d = drawnAt(app, v->at - 1, v->slide - VIEW_SCREEN_W);
        drawPicture(&d, now_ns);
    } else if (v->slide < 0 && v->at + 1 < count) {
        Drawn d = drawnAt(app, v->at + 1, v->slide + VIEW_SCREEN_W);
        drawPicture(&d, now_ns);
    }
    Drawn d = drawnAt(app, v->at, v->slide);
    if (v->fade_ns && v->fade_from < count) {
        Drawn from = drawnAt(app, v->fade_from, 0);
        drawPicture(&from, now_ns);
        uint64_t age = now_ns - v->fade_ns;
        d.alpha = age >= SHOW_FADE_NS ? 255 : (unsigned)(age * 255 / SHOW_FADE_NS);
        gfxBlendRect(0, 0, GFX_WIDTH, GFX_HEIGHT, GFX_RGB(0, 0, 0), d.alpha);
    }
    drawPicture(&d, now_ns);
    if (v->detail && d.shot && v->detail_key == d.shot->key)
        tilePicDraw(v->detail, &d.view, d.photo->w, d.photo->h, d.orientation, d.dx, 255);
}

// --- The bars ---

// A button of the top bar, right to left from right: its console button's
// badge, then its icon, drawn by the caller around the x returned. *left: its left edge.
static float drawBarButton(int right, const char *key, HitKind kind, int *left)
{
    int key_w = uiButtonWidth(key), w = key_w + ICON_W + 24, x = right - w, y = (BAR_H - PILL_H) / 2;
    gfxFillRoundRect(x, y, w, PILL_H, PILL_H / 2, COLOR_SURFACE_HI);
    uiDrawButton(x + 9, BAR_H / 2.0f, key, COLOR_SURFACE, COLOR_DIM);
    uiHitAdd(x - BUTTON_GAP / 2, 0, w + BUTTON_GAP, BAR_H, kind, 0);
    *left = x;
    return (float)(x + 9 + key_w + 6) + ICON_W / 2.0f;
}

static void drawTurnIcon(float cx, float cy)
{
    gfxArc(cx, cy, 9.0f, 2.5f, -0.3f, 4.7f, COLOR_TEXT);
    gfxTriangle(cx + 1.0f, cy - 14.0f, cx + 1.0f, cy - 4.0f, cx + 8.0f, cy - 9.0f, COLOR_TEXT);
}

// Copy and share: an arrow up out of a tray.
static void drawSendIcon(float cx, float cy)
{
    gfxFillRect((int)cx - 2, (int)cy - 6, 4, 13, COLOR_TEXT);
    gfxTriangle(cx - 8.0f, cy - 5.0f, cx + 8.0f, cy - 5.0f, cx, cy - 14.0f, COLOR_TEXT);
    gfxFillRect((int)cx - 11, (int)cy + 10, 22, 3, COLOR_TEXT);
    gfxFillRect((int)cx - 11, (int)cy + 2, 3, 10, COLOR_TEXT);
    gfxFillRect((int)cx + 8, (int)cy + 2, 3, 10, COLOR_TEXT);
}

// The date, or the name for a photo without one; and its place among the rest.
static void drawTitle(const App *app, const Photo *p, int x, int max_w)
{
    char title[128], small[PHOTO_PATH_MAX + 64], shown[32];
    const char *name = capsMemShownName(p->path, shown, sizeof(shown)) ? shown : photoName(p->path);
    dateDay(title, sizeof(title), p->taken);
    if (p->date_source == DATE_NONE)
        snprintf(title, sizeof(title), "%s", name);
    snprintf(small, sizeof(small), "%d / %d  \xC2\xB7  %s", (int)app->viewer.at + 1,
             (int)app->viewer.from->list.count, name);
    fontDrawClipped(FONT_BOLD, 21, x, 10, max_w, title, COLOR_TEXT);
    fontDrawClipped(FONT_REGULAR, 16, x, 37, max_w, small, COLOR_DIM);
}

// Each button shows the console button that does the same (memory: every control has a button path).
static void drawTopBar(App *app, const Photo *p, uint32_t photo)
{
    gfxBlendRect(0, 0, GFX_WIDTH, BAR_H, GFX_RGB(0x10, 0x10, 0x12), 200);
    float mid = BAR_H / 2.0f;
    gfxTriangle(MARGIN, mid, MARGIN + 13.0f, mid - 10.0f, MARGIN + 13.0f, mid + 10.0f, COLOR_TEXT);
    uiHitAdd(0, 0, MARGIN + 40, BAR_H, HIT_PHOTO_BACK, 0);
    int left = GFX_WIDTH - MARGIN;
    float cx = drawBarButton(left, "ZR", HIT_PHOTO_SHOW, &left);
    gfxTriangle(cx - 6, mid - 9, cx - 6, mid + 9, cx + 9, mid, COLOR_TEXT);
    cx = drawBarButton(left - BUTTON_GAP, "RS", HIT_PHOTO_TURN, &left);
    drawTurnIcon(cx, mid + 2);
    cx = drawBarButton(left - BUTTON_GAP, "X", HIT_PHOTO_INFO, &left);
    fontDrawCentered(FONT_BOLD, 22, cx, mid, "i", COLOR_TEXT);
    cx = drawBarButton(left - BUTTON_GAP, "Y", HIT_PHOTO_STAR, &left);
    bool on = appIsFavorite(app, photo);
    uiDrawStar(cx, mid, 12.0f, on, on ? COLOR_STAR : COLOR_TEXT);
    cx = drawBarButton(left - BUTTON_GAP, "ZL", HIT_PHOTO_SEND, &left);
    drawSendIcon(cx, mid);
    drawTitle(app, p, MARGIN + 40, left - MARGIN - 60);
}

static void drawBottomBar(App *app)
{
    const Viewer *v = &app->viewer;
    bool zoomed = viewZoomed(&v->view);
    gfxBlendRect(0, FOOTER_Y, GFX_WIDTH, GFX_HEIGHT - FOOTER_Y, GFX_RGB(0x10, 0x10, 0x12), 200);
    char percent[16];
    snprintf(percent, sizeof(percent), "%d %%", viewPercent(&v->view));
    int w = fontTextWidth(FONT_BOLD, 17, percent);
    fontDraw(FONT_BOLD, 17, GFX_WIDTH - MARGIN - w, FOOTER_Y + 19, percent, COLOR_DIM);
    const char *help =
        zoomed ? T("[<>^v] move  [RS] zoom  [A] whole photo  [L][R] photo  [-] bars  [B] back")
               : T("[<>] photo  [^] zoom  [A] 100 %  [-] bars  [B] back");
    uiDrawHelp(MARGIN, FOOTER_Y + 28.0f, GFX_WIDTH - 2 * MARGIN - w - 20, help);
}

// Where taps on the photo go: its sides change it, when it isn't zoomed in.
static void addTargets(const App *app)
{
    const Viewer *v = &app->viewer;
    uiHitAdd(0, 0, GFX_WIDTH, GFX_HEIGHT, HIT_PHOTO, 0);
    if (viewZoomed(&v->view))
        return;
    if (v->at > 0)
        uiHitAdd(0, 0, SIDE_W, GFX_HEIGHT, HIT_PHOTO_PREV, 0);
    if (v->at + 1 < v->from->list.count && !v->info)  // The details are there.
        uiHitAdd(GFX_WIDTH - SIDE_W, 0, SIDE_W, GFX_HEIGHT, HIT_PHOTO_NEXT, 0);
}

void uiDrawPhoto(App *app, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    gfxClear(GFX_RGB(0, 0, 0));
    long photo = appViewerPhoto(app);
    if (photo < 0)
        return;
    const Photo *p = &app->index.items[photo];
    drawShown(app, now_ns);
    if (v->show.running) {
        uiHitAdd(0, 0, GFX_WIDTH, GFX_HEIGHT, HIT_SHOW_PAUSE, 0);
        return;
    }
    addTargets(app);
    if (v->bars) {
        drawTopBar(app, p, (uint32_t)photo);
        drawBottomBar(app);
    }
    if (v->info)
        uiDrawInfo(app, p, appViewerShot(app, v->at));
}
