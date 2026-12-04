// The viewer's buttons, sticks and touches.
#include <math.h>
#include <stdlib.h>

#include "app.h"
#include "buttons.h"
#include "gfx.h"
#include "ui_hit.h"

#define ZOOM_STEP 1.5f
#define PAN_STEP 180.0f            // Framebuffer pixels a press of the d-pad.
#define PAN_PER_S 1700.0f          // The left stick's, and
#define ZOOM_PER_S 3.2f            // the right one's.
#define STICK_DEAD 0.25f
#define DOUBLE_TAP_NS 300000000ull
#define DOUBLE_TAP_PX 60.0f
#define SWIPE 260.0f               // A drag this far changes the photo,
#define SWIPE_FLING 700.0          // or let go this fast (layout pixels a second).
#define END_PULL 90.0f             // How far a photo can be dragged where there's no other.

static const float MIDDLE_X = VIEW_SCREEN_W / 2, MIDDLE_Y = VIEW_SCREEN_H / 2;

static void pauseShow(App *app, uint64_t now_ns)
{
    if (app->viewer.show.running)
        appShowToggle(app, now_ns);
}

static void showButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    if (pressed & (HidNpadButton_A | HidNpadButton_B | HidNpadButton_ZR)) {
        pauseShow(app, now_ns);
        return;
    }
    if (pressed & (BUTTONS_LEFT | HidNpadButton_L))
        appViewerGo(app, -1);
    if (pressed & (BUTTONS_RIGHT | HidNpadButton_R))
        appViewerGo(app, 1);
    if (pressed & HidNpadButton_Y)
        appToggleFavorite(app, (uint32_t)appViewerPhoto(app), now_ns);
}

// The d-pad and the left stick: changing photos and zooming at fit; moving when zoomed in
// (the stick then moves it smoothly, in appViewerSticks). The right stick's sides do as the d-pad's
// (its up and down zoom, in appViewerSticks).
static void moveButtons(App *app, uint64_t pressed)
{
    Viewer *v = &app->viewer;
    if (!viewZoomed(&v->view)) {
        if (pressed & (BUTTONS_LEFT | HidNpadButton_StickRLeft))
            appViewerGo(app, -1);
        if (pressed & (BUTTONS_RIGHT | HidNpadButton_StickRRight))
            appViewerGo(app, 1);
        if (pressed & BUTTONS_UP)
            viewZoom(&v->view, ZOOM_STEP, MIDDLE_X, MIDDLE_Y, false);
        return;
    }
    if (pressed & (HidNpadButton_Left | HidNpadButton_StickRLeft))
        viewPan(&v->view, PAN_STEP, 0);
    if (pressed & (HidNpadButton_Right | HidNpadButton_StickRRight))
        viewPan(&v->view, -PAN_STEP, 0);
    if (pressed & HidNpadButton_Up)
        viewPan(&v->view, 0, PAN_STEP);
    if (pressed & HidNpadButton_Down)
        viewPan(&v->view, 0, -PAN_STEP);
}

static void turnPhoto(App *app)
{
    app->viewer.turn = (app->viewer.turn + 1) % 4;
}

void appViewerButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (pressed & HidNpadButton_Plus) {
        pauseShow(app, now_ns);
        appOpenMenu(app);
        return;
    }
    if (v->show.running) {
        showButtons(app, pressed, now_ns);
        return;
    }
    if (pressed & HidNpadButton_B) {
        if (v->info)
            v->info = false;
        else
            appViewerClose(app);
        return;
    }
    moveButtons(app, pressed);
    if (pressed & HidNpadButton_L)
        appViewerGo(app, -1);
    if (pressed & HidNpadButton_R)
        appViewerGo(app, 1);
    if (pressed & HidNpadButton_A)
        viewToggle(&v->view, MIDDLE_X, MIDDLE_Y);
    if (pressed & HidNpadButton_X)
        v->info = !v->info;
    if (pressed & HidNpadButton_Y)
        appToggleFavorite(app, (uint32_t)appViewerPhoto(app), now_ns);
    if (pressed & HidNpadButton_Minus)
        v->bars = !v->bars;
    if (pressed & HidNpadButton_StickR)
        turnPhoto(app);
    if (pressed & HidNpadButton_ZR)
        appShowToggle(app, now_ns);
    if (pressed & HidNpadButton_ZL)
        appOpenSendPage(app);  // The top bar's Copy and share.
}

static float stick(float v)
{
    if (fabsf(v) < STICK_DEAD)
        return 0.0f;
    float past = (fabsf(v) - STICK_DEAD) / (1.0f - STICK_DEAD);
    return (v > 0 ? past : -past) * past;  // Gentle near the middle.
}

void appViewerSticks(App *app, float lx, float ly, float ry, float seconds)
{
    Viewer *v = &app->viewer;
    if (!v->open || v->show.running || app->overlay != OVERLAY_NONE)
        return;
    float zoom = stick(ry);
    if (zoom != 0.0f)
        viewZoom(&v->view, powf(ZOOM_PER_S, -zoom * seconds), MIDDLE_X, MIDDLE_Y, true);
    float dx = stick(lx), dy = stick(ly);
    if (viewZoomed(&v->view) && (dx != 0.0f || dy != 0.0f))
        viewPan(&v->view, -dx * PAN_PER_S * seconds, -dy * PAN_PER_S * seconds);
}

// --- Touch ---

void appViewerPinch(App *app, float factor, float x, float y, float dx, float dy)
{
    Viewer *v = &app->viewer;
    v->tap_waiting = false;
    v->dragging = false;
    v->slide = 0.0f;
    viewPan(&v->view, dx * GFX_SCALE, dy * GFX_SCALE);
    viewZoom(&v->view, factor, x * GFX_SCALE, y * GFX_SCALE, true);
}

static void dragAcross(App *app, const TouchEvent *e)
{
    Viewer *v = &app->viewer;
    v->dragging = true;
    v->slide += (float)e->dx * GFX_SCALE;
    bool end = (v->slide > 0 && v->at == 0) || (v->slide < 0 && v->at + 1 >= v->from->list.count);
    if (end && fabsf(v->slide) > END_PULL)
        v->slide = v->slide > 0 ? END_PULL : -END_PULL;
}

static void letGo(App *app)
{
    Viewer *v = &app->viewer;
    v->dragging = false;
    v->drag_axis = 0;
    double speed = app->kinetic.velocity;  // Left is positive, as the lists'.
    kineticStop(&app->kinetic);
    if (v->slide < -SWIPE || (v->slide < -20 && speed > SWIPE_FLING))
        appViewerGo(app, 1);
    else if (v->slide > SWIPE || (v->slide > 20 && speed < -SWIPE_FLING))
        appViewerGo(app, -1);
}

void appViewerTouch(App *app, const TouchEvent *e, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    if (e->type == TOUCH_PRESS) {
        kineticStop(&app->kinetic);
        v->drag_axis = 0;
        return;
    }
    if (e->type == TOUCH_TAP) {
        appTap(app, e->x, e->y, now_ns);
        return;
    }
    if (e->type == TOUCH_DRAG_END) {
        if (v->dragging)
            letGo(app);
        v->drag_axis = 0;
        return;
    }
    if (e->type != TOUCH_DRAG || v->show.running)
        return;
    const HitRegion *start = uiHitFind(e->start_x, e->start_y);
    bool photo = start && (start->kind == HIT_PHOTO || start->kind == HIT_PHOTO_PREV || start->kind == HIT_PHOTO_NEXT);
    if (!v->drag_axis) {
        int across = abs(e->x - e->start_x), down = abs(e->y - e->start_y);
        v->drag_axis = !photo ? 3 : viewZoomed(&v->view) ? 2 : across > down ? 1 : 3;
    }
    if (v->drag_axis == 2) {
        viewPan(&v->view, (float)e->dx * GFX_SCALE, (float)e->dy * GFX_SCALE);
    } else if (v->drag_axis == 1) {
        kineticDrag(&app->kinetic, app->kinetic.dragging ? -e->dx : 0, now_ns);
        dragAcross(app, e);
    }
}

static void tapPhoto(App *app, int x, int y, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    float fx = (float)x * GFX_SCALE, fy = (float)y * GFX_SCALE;
    bool twice = v->tap_waiting && now_ns - v->last_tap_ns <= DOUBLE_TAP_NS &&
                 hypotf(fx - v->last_tap_x, fy - v->last_tap_y) < DOUBLE_TAP_PX;
    v->tap_waiting = !twice;
    v->last_tap_ns = now_ns;
    v->last_tap_x = fx;
    v->last_tap_y = fy;
    if (twice)
        viewToggle(&v->view, fx, fy);
}

bool appViewerTap(App *app, int kind, int arg, int x, int y, uint64_t now_ns)
{
    Viewer *v = &app->viewer;
    (void)arg;
    switch (kind) {
    case HIT_PHOTO: tapPhoto(app, x, y, now_ns); break;
    case HIT_PHOTO_PREV: appViewerGo(app, -1); break;
    case HIT_PHOTO_NEXT: appViewerGo(app, 1); break;
    case HIT_PHOTO_BACK: appViewerClose(app); break;
    case HIT_PHOTO_STAR: appToggleFavorite(app, (uint32_t)appViewerPhoto(app), now_ns); break;
    case HIT_PHOTO_INFO: v->info = !v->info; break;
    case HIT_PHOTO_TURN: turnPhoto(app); break;
    case HIT_PHOTO_SHOW: appShowToggle(app, now_ns); break;
    case HIT_PHOTO_SEND: appOpenSendPage(app); break;
    case HIT_SHOW_PAUSE: pauseShow(app, now_ns); break;
    default: return false;
    }
    return true;
}
