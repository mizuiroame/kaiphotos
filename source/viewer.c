#include "viewer.h"

#include <math.h>

#define ZOOMED_SLACK 1.01f
#define EASE_PER_S 14.0f
#define CLOSE_ENOUGH 0.002f

static float minf(float a, float b)
{
    return a < b ? a : b;
}

static float maxf(float a, float b)
{
    return a > b ? a : b;
}

float viewFit(const View *v)
{
    return minf(minf(VIEW_SCREEN_W / v->w, VIEW_SCREEN_H / v->h), VIEW_GROW_MAX / v->detail);
}

float viewFull(const View *v)
{
    return 1.0f / v->detail;
}

static float closest(const View *v)
{
    return maxf(VIEW_ZOOM_MAX * viewFull(v), VIEW_ZOOM_FIT * viewFit(v));
}

// The photo stays on the screen: centered on a side that fits, else no empty edge.
static void hold(View *v)
{
    float hw = VIEW_SCREEN_W / 2 / v->scale, hh = VIEW_SCREEN_H / 2 / v->scale;
    v->cx = v->w <= 2 * hw ? v->w / 2 : minf(maxf(v->cx, hw), v->w - hw);
    v->cy = v->h <= 2 * hh ? v->h / 2 : minf(maxf(v->cy, hh), v->h - hh);
}

void viewStart(View *v, float w, float h, float detail)
{
    v->w = maxf(w, 1.0f);
    v->h = maxf(h, 1.0f);
    v->detail = maxf(detail, 1.0f);
    viewReset(v);
}

void viewReset(View *v)
{
    v->scale = v->target = viewFit(v);
    v->cx = v->w / 2;
    v->cy = v->h / 2;
    v->ax = VIEW_SCREEN_W / 2;
    v->ay = VIEW_SCREEN_H / 2;
    v->px = v->cx;
    v->py = v->cy;
}

bool viewZoomed(const View *v)
{
    return v->target > viewFit(v) * ZOOMED_SLACK;
}

void viewToScreen(const View *v, float x, float y, float *sx, float *sy)
{
    *sx = VIEW_SCREEN_W / 2 + (x - v->cx) * v->scale;
    *sy = VIEW_SCREEN_H / 2 + (y - v->cy) * v->scale;
}

void viewToPhoto(const View *v, float sx, float sy, float *x, float *y)
{
    *x = v->cx + (sx - VIEW_SCREEN_W / 2) / v->scale;
    *y = v->cy + (sy - VIEW_SCREEN_H / 2) / v->scale;
}

// The scale becomes s, the anchored point staying where it is.
static void setScale(View *v, float s)
{
    v->scale = s;
    v->cx = v->px - (v->ax - VIEW_SCREEN_W / 2) / s;
    v->cy = v->py - (v->ay - VIEW_SCREEN_H / 2) / s;
    hold(v);
}

void viewZoom(View *v, float factor, float sx, float sy, bool now)
{
    v->ax = sx;
    v->ay = sy;
    viewToPhoto(v, sx, sy, &v->px, &v->py);
    v->target = minf(maxf((now ? v->scale : v->target) * factor, viewFit(v)), closest(v));
    if (now)
        setScale(v, v->target);
}

void viewToggle(View *v, float sx, float sy)
{
    float fit = viewFit(v), full = viewFull(v);
    // A photo no bigger than the screen: twice its size at fit, instead of 100 %.
    float to = viewZoomed(v) ? fit : full > fit * 1.2f ? full : fit * 2.0f;
    viewZoom(v, to / v->target, sx, sy, false);
}

bool viewPan(View *v, float dx, float dy)
{
    float cx = v->cx, cy = v->cy;
    v->cx -= dx / v->scale;
    v->cy -= dy / v->scale;
    hold(v);
    v->target = v->scale;  // A finger stops a zoom where it is.
    return fabsf(v->cx - cx) > 0.001f || fabsf(v->cy - cy) > 0.001f;
}

bool viewStep(View *v, float seconds)
{
    if (v->scale == v->target)
        return false;
    float t = 1.0f - expf(-EASE_PER_S * seconds);
    float s = v->scale * powf(v->target / v->scale, t);
    if (fabsf(s / v->target - 1.0f) < CLOSE_ENOUGH)
        s = v->target;
    setScale(v, s);
    return v->scale != v->target;
}

void viewVisible(const View *v, float margin, float *x, float *y, float *w, float *h)
{
    float hw = VIEW_SCREEN_W / 2 / v->scale * (1 + margin), hh = VIEW_SCREEN_H / 2 / v->scale * (1 + margin);
    float x0 = maxf(v->cx - hw, 0), y0 = maxf(v->cy - hh, 0);
    float x1 = minf(v->cx + hw, v->w), y1 = minf(v->cy + hh, v->h);
    *x = x0, *y = y0, *w = maxf(x1 - x0, 0), *h = maxf(y1 - y0, 0);
}

int viewDenominator(const View *v, float shown)
{
    float wanted = minf(v->scale * v->detail, 1.0f);  // Decoded pixels per photo pixel.
    if (wanted <= shown * 1.05f)
        return 0;
    int denom = 1;
    while (denom < 8 && 1.0f / (float)(denom * 2) >= wanted * 0.99f)
        denom *= 2;
    return denom;
}

int viewPercent(const View *v)
{
    return (int)(v->scale * v->detail * 100.0f + 0.5f);
}
