// The viewer: the photo shown and its neighbours, kept decoded; the detail of
// what's on the screen when zoomed in; and the slideshow.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "gfx.h"
#include "lang.h"
#include "orient.h"

#define PRIORITY_SHOWN 100
#define PRIORITY_DETAIL 90
#define PRIORITY_NEXT 60
#define PRIORITY_OTHER 50
#define STILL_NS 300000000ull       // The view stays this long before its detail is read.
#define DETAIL_MARGIN 0.25f
#define DETAIL_SIDE 4000            // Decoded pixels a side, at most.
#define SLIDE_EASE_PER_S 13.0f
#define MOVED 0.01f

static uint32_t g_stamp;

static const Photo *photoAt(const App *app, size_t at)
{
    const PhotoList *list = &app->viewer.from->list;
    return at < list->count ? &app->index.items[list->photos[at]] : NULL;
}

long appViewerPhoto(const App *app)
{
    const Viewer *v = &app->viewer;
    return v->open && v->at < v->from->list.count ? (long)v->from->list.photos[v->at] : -1;
}

int appViewerOrientation(const App *app, uint32_t photo, bool shown)
{
    int orientation = orientClean(app->index.items[photo].orientation);
    for (int i = 0; shown && i < app->viewer.turn; i++)
        orientation = orientTurned(orientation);
    return orientation;
}

// --- The pictures held ---

static void freeShot(Shot *s)
{
    loadCancel(s->ticket);
    tilePicFree(s->pic);
    memset(s, 0, sizeof(*s));
}

static void freeDetail(Viewer *v)
{
    loadCancel(v->detail_ticket);
    tilePicFree(v->detail);
    v->detail = NULL;
    v->detail_ticket = 0;
    v->detail_key = 0;
}

void appViewerDrop(App *app)
{
    for (int i = 0; i <= SHOTS; i++)
        freeShot(&app->viewer.shots[i]);
    freeDetail(&app->viewer);
}

static Shot *shotOf(Viewer *v, uint64_t key)
{
    for (int i = 0; i <= SHOTS; i++)
        if (v->shots[i].key == key)
            return &v->shots[i];
    return NULL;
}

Shot *appViewerShot(App *app, size_t at)
{
    const Photo *p = photoAt(app, at);
    return p ? shotOf(&app->viewer, photoKey(p)) : NULL;
}

static void askShot(App *app, Shot *s, const Photo *p, int priority)
{
    LoadJob job = {.kind = LOAD_VIEW, .key = s->key, .priority = priority};
    snprintf(job.path, sizeof(job.path), "%s", p->path);
    bool best = app->config.quality == QUALITY_BEST;
    int w = best ? IMG_OUT_SIDE_MAX : (int)(GFX_FB_WIDTH * gfxDetail());
    int h = best ? IMG_OUT_SIDE_MAX : (int)(GFX_FB_HEIGHT * gfxDetail());
    bool swap = orientSwaps(p->orientation);
    job.request.max_w = swap ? h : w;
    job.request.max_h = swap ? w : h;
    s->ticket = loadSubmit(&job);
}

// The photo's shot, the one seen longest ago making room for it; asked for if it isn't there.
static Shot *wantShot(App *app, size_t at, int priority)
{
    const Photo *p = photoAt(app, at);
    if (!p)
        return NULL;
    uint64_t key = photoKey(p);
    Shot *s = shotOf(&app->viewer, key);
    if (!s) {
        s = &app->viewer.shots[0];
        for (int i = 1; i <= SHOTS; i++)
            if (app->viewer.shots[i].stamp < s->stamp)
                s = &app->viewer.shots[i];
        freeShot(s);
        s->key = key;
        s->photo = app->viewer.from->list.photos[at];
    }
    s->stamp = ++g_stamp;
    if (!s->loaded && !s->ticket)
        askShot(app, s, p, priority);
    return s;
}

static void takeShots(App *app)
{
    LoadDone done;
    while (loadTake(LOAD_VIEW, &done)) {
        Shot *s = shotOf(&app->viewer, done.key);
        if (!s || s->ticket != done.ticket) {
            imgPixelsFree(&done.px);
            continue;
        }
        s->ticket = 0;
        s->loaded = true;
        s->error = done.error;
        s->from_exif = done.from_exif;
        s->has_exif = done.has_exif;
        s->exif = done.exif;
        s->info = done.info;
        s->ms = done.ms;
        if (done.px.px) {
            s->pic = tilePicMake(&done.px);
            if (!s->pic)
                s->error = IMG_ERR_MEMORY;
        }
        imgPixelsFree(&done.px);
    }
}

static void takeDetail(App *app)
{
    Viewer *v = &app->viewer;
    LoadDone done;
    while (loadTake(LOAD_DETAIL, &done)) {
        if (done.ticket == v->detail_ticket) {
            v->detail_ticket = 0;
            if (done.error == IMG_OK) {
                tilePicFree(v->detail);
                v->detail = tilePicMake(&done.px);
                v->detail_key = done.key;
                v->detail_denom = v->wanted_denom;
            }
        }
        imgPixelsFree(&done.px);
    }
}

// --- The detail ---

// The part of the stored photo to read for what's on the screen.
static void detailRegion(const App *app, uint32_t photo, int denom, float margin, ImgRequest *r)
{
    const Photo *p = &app->index.items[photo];
    int orientation = appViewerOrientation(app, photo, true);
    float x, y, w, h, ax, ay, bx, by;
    viewVisible(&app->viewer.view, margin, &x, &y, &w, &h);
    orientToStored(orientation, (float)p->w, (float)p->h, x, y, &ax, &ay);
    orientToStored(orientation, (float)p->w, (float)p->h, x + w, y + h, &bx, &by);
    float x0 = fminf(ax, bx), y0 = fminf(ay, by), rw = fabsf(bx - ax), rh = fabsf(by - ay);
    float limit = (float)(DETAIL_SIDE * denom);
    if (rw > limit) {
        x0 += (rw - limit) / 2;
        rw = limit;
    }
    if (rh > limit) {
        y0 += (rh - limit) / 2;
        rh = limit;
    }
    *r = (ImgRequest){.rx = (int)x0, .ry = (int)y0, .rw = (int)ceilf(rw) + 1, .rh = (int)ceilf(rh) + 1, .denom = denom};
}

static bool detailCovers(const App *app, uint32_t photo, int denom)
{
    const Viewer *v = &app->viewer;
    if (!v->detail || v->detail_key != photoKey(&app->index.items[photo]) || v->detail_denom > denom)
        return false;
    ImgRequest r;
    int x, y, w, h;
    detailRegion(app, photo, denom, 0.0f, &r);
    tilePicPart(v->detail, &x, &y, &w, &h);
    const Photo *p = &app->index.items[photo];
    int right = r.rx + r.rw > p->w ? p->w : r.rx + r.rw, bottom = r.ry + r.rh > p->h ? p->h : r.ry + r.rh;
    return x <= r.rx && y <= r.ry && x + w >= right - 1 && y + h >= bottom - 1;
}

static bool viewMoved(const View *a, const View *b)
{
    return fabsf(a->scale - b->scale) > MOVED * a->scale || fabsf(a->cx - b->cx) * a->scale > 1.0f ||
           fabsf(a->cy - b->cy) * a->scale > 1.0f;
}

static void updateDetail(App *app, const Shot *s, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (viewMoved(&v->view, &v->last_view)) {
        v->last_view = v->view;
        v->still_ns = now_ns;
        loadCancel(v->detail_ticket);  // Of another place now.
        v->detail_ticket = 0;
    }
    if (!s || !s->pic || s->error != IMG_OK || v->slide != 0.0f || now_ns - v->still_ns < STILL_NS)
        return;
    int denom = viewDenominator(&v->view, tilePicDensity(s->pic));
    if (!denom) {
        if (v->detail && v->detail_key != s->key)
            freeDetail(v);
        return;
    }
    if (v->detail_ticket || detailCovers(app, s->photo, denom))
        return;
    LoadJob job = {.kind = LOAD_DETAIL, .key = s->key, .priority = PRIORITY_DETAIL};
    snprintf(job.path, sizeof(job.path), "%s", app->index.items[s->photo].path);
    detailRegion(app, s->photo, denom, DETAIL_MARGIN, &job.request);
    v->wanted_denom = denom;
    v->detail_ticket = loadSubmit(&job);
}

// --- Opening and moving ---

// The view for the photo shown, if it's another one (or it was turned).
static void setUpView(App *app)
{
    Viewer *v = &app->viewer;
    const Photo *p = photoAt(app, v->at);
    if (!p)
        return;
    uint64_t key = photoKey(p) * 4 + (uint64_t)v->turn;
    float detail = gfxDetail();
    if (key == v->view_key && v->view.detail == detail)
        return;
    bool swap = orientSwaps(appViewerOrientation(app, v->from->list.photos[v->at], true));
    float w = p->w > 0 ? (float)p->w : 1600.0f, h = p->h > 0 ? (float)p->h : 900.0f;
    viewStart(&v->view, swap ? h : w, swap ? w : h, detail);
    v->last_view = v->view;
    v->view_key = key;
    loadCancel(v->detail_ticket);
    v->detail_ticket = 0;
}

void appViewerOpen(App *app, GridView *from, size_t at, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (at >= from->list.count)
        return;
    showStop(&v->show);
    v->open = true;
    v->from = from;
    v->at = at;
    v->turn = 0;
    v->view_key = 0;
    v->slide = 0.0f;
    v->bars = true;
    v->info = false;
    v->dragging = v->tap_waiting = v->pinched = false;
    v->fade_ns = 0;
    v->last_tap_ns = 0;
    v->still_ns = now_ns;
    kineticStop(&app->kinetic);
    setUpView(app);
}

void appViewerClose(App *app)
{
    Viewer *v = &app->viewer;
    if (!v->open)
        return;
    showStop(&v->show);
    appViewerDrop(app);
    v->open = false;
    GridView *from = v->from;
    if (from == &app->grids[VIEW_FAVORITES]) {  // Its stars may have changed.
        from->built = false;
        appGrid(app);
    }
    if (from == appGrid(app))
        appGridCursorTo(app, from->albums.count + v->at);
}

static void goTo(App *app, size_t at)
{
    Viewer *v = &app->viewer;
    v->at = at;
    v->turn = 0;
    v->tap_waiting = false;
    setUpView(app);
}

void appViewerGo(App *app, int delta)
{
    Viewer *v = &app->viewer;
    size_t count = v->from->list.count;
    if ((delta < 0 && v->at == 0) || (delta > 0 && v->at + 1 >= count))
        return;
    goTo(app, delta < 0 ? v->at - 1 : v->at + 1);
    v->fade_ns = 0;
    v->slide += delta > 0 ? VIEW_SCREEN_W : -VIEW_SCREEN_W;
    if (fabsf(v->slide) > VIEW_SCREEN_W)
        v->slide = v->slide > 0 ? VIEW_SCREEN_W : -VIEW_SCREEN_W;
    if (v->show.running) {  // By hand: the slideshow goes on from this one.
        for (size_t i = 0; i < v->show.count; i++)
            if (v->show.order[i] == v->at)
                v->show.at = i;
        v->show.shown_ns = 0;
    }
}

// --- The slideshow ---

static bool isWide(size_t position, const void *arg)
{
    const App *app = arg;
    const Photo *p = photoAt(app, position);
    int w, h;
    if (!p || p->error != IMG_OK)
        return false;
    photoUprightSize(p, &w, &h);
    return w >= h;
}

static bool isShown(size_t position, const void *arg)
{
    const Photo *p = photoAt(arg, position);
    return p && p->error == IMG_OK;
}

bool appShowFrom(App *app, GridView *from, size_t at, ShowOrder order, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (!v->open || v->from != from)
        appViewerOpen(app, from, at, now_ns);
    if (!v->open || !showStart(&v->show, from->list.count, v->at, order, now_ns, app->config.show_landscape ? isWide : isShown,
                               app)) {
        appToast(app, T("There are no photos to show."), now_ns);
        return false;
    }
    if (showPosition(&v->show) != v->at)
        goTo(app, showPosition(&v->show));
    viewReset(&v->view);
    v->slide = 0.0f;
    v->info = false;
    v->bars = false;
    return true;
}

void appShowToggle(App *app, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (v->show.running) {
        showStop(&v->show);
        v->bars = true;
        v->fade_ns = 0;
        return;
    }
    appShowFrom(app, v->from, v->at, (ShowOrder)app->config.show_order, now_ns);
}

static void updateShow(App *app, const Shot *s, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (v->fade_ns && now_ns - v->fade_ns >= SHOW_FADE_NS)
        v->fade_ns = 0;
    if (!v->show.running)
        return;
    if (s && s->loaded && (!s->pic || tilePicReady(s->pic)))
        showSeen(&v->show, now_ns);
    if (!showDue(&v->show, now_ns, app->config.show_seconds))
        return;
    Shot *next = appViewerShot(app, showNextPosition(&v->show));
    if (next && next->loaded && (!next->pic || tilePicReady(next->pic))) {
        size_t from = v->at;
        showAdvance(&v->show);
        goTo(app, showPosition(&v->show));
        v->fade_from = from;
        v->fade_ns = app->config.show_transition == SHOW_FADE && from != v->at ? now_ns : 0;
    }
}

// --- Each frame ---

static void wantShots(App *app)
{
    Viewer *v = &app->viewer;
    if (v->fade_ns)
        wantShot(app, v->fade_from, PRIORITY_OTHER);  // Kept while it fades.
    if (v->show.running) {
        wantShot(app, showNextPosition(&v->show), PRIORITY_NEXT);
    } else {
        if (v->at > 0)
            wantShot(app, v->at - 1, PRIORITY_OTHER);
        wantShot(app, v->at + 1, PRIORITY_NEXT);
    }
    wantShot(app, v->at, PRIORITY_SHOWN);
}

static void sendPictures(App *app, Shot *shown)
{
    Viewer *v = &app->viewer;
    if (shown)
        tilePicSend(shown->pic);
    tilePicSend(v->detail);
    for (int i = 0; i <= SHOTS; i++)
        tilePicSend(v->shots[i].pic);
}

void appViewerUpdate(App *app, float seconds, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    tilesFrame();
    if (!v->open)
        return;
    takeShots(app);
    takeDetail(app);
    setUpView(app);
    wantShots(app);
    Shot *shown = appViewerShot(app, v->at);
    sendPictures(app, shown);
    viewStep(&v->view, seconds);
    if (!v->dragging && v->slide != 0.0f) {
        v->slide *= expf(-SLIDE_EASE_PER_S * seconds);
        if (fabsf(v->slide) < 1.0f)
            v->slide = 0.0f;
    }
    if (v->tap_waiting && now_ns - v->last_tap_ns > 300000000ull) {
        v->tap_waiting = false;
        v->bars = !v->bars;
    }
    updateDetail(app, shown, now_ns);
    updateShow(app, shown, now_ns);
}
