// The photo on the screen: how big and what part, moved and zoomed. Pure
// geometry: sizes in the photo's upright pixels and in framebuffer pixels
// (gfx.h); the drawing and the loading work from it.
#pragma once

#include <stdbool.h>

#define VIEW_SCREEN_W 1920.0f
#define VIEW_SCREEN_H 1080.0f
#define VIEW_GROW_MAX 4.0f     // A small picture fills the screen up to this many times its size.
#define VIEW_ZOOM_MAX 8.0f     // Closest: a photo's pixel this many of the screen's,
#define VIEW_ZOOM_FIT 4.0f     // or this many times its size at fit, if that is more.

typedef struct {
    float w, h;          // The photo, upright.
    float detail;        // Screen pixels per framebuffer pixel (gfxDetail).
    float scale;         // Framebuffer pixels per photo pixel now,
    float target;        // and where it's going (a zoom moves smoothly).
    float cx, cy;        // The photo's point at the screen's center.
    float ax, ay;        // The screen's point that stays in place while it zooms,
    float px, py;        // and the photo's point there.
} View;

// A photo of w x h upright pixels, at fit.
void viewStart(View *v, float w, float h, float detail);
// The scale at which it fits the screen, and the one where a photo pixel is a screen pixel.
float viewFit(const View *v);
float viewFull(const View *v);
bool viewZoomed(const View *v);
// Zooms by factor around the screen's point (framebuffer pixels), smoothly or at once (a pinch).
void viewZoom(View *v, float factor, float sx, float sy, bool now);
// Between fit and 100 %, around the screen's point.
void viewToggle(View *v, float sx, float sy);
void viewReset(View *v);  // Back to fit, at once.
// The photo follows a finger: dx, dy framebuffer pixels. False if it can't move that way any more.
bool viewPan(View *v, float dx, float dy);
// A frame of the zoom. True while it still moves.
bool viewStep(View *v, float seconds);
// Where the photo's point is on the screen, and back.
void viewToScreen(const View *v, float x, float y, float *sx, float *sy);
void viewToPhoto(const View *v, float sx, float sy, float *x, float *y);
// The part of the photo on the screen, with a margin around it (a share of it).
void viewVisible(const View *v, float margin, float *x, float *y, float *w, float *h);
// The detail wanted: 1, 2, 4 or 8 photo pixels to one decoded; 0 if the picture
// at fit, decoded at shown pixels per photo pixel, is enough.
int viewDenominator(const View *v, float shown);
// The zoom as a share of a photo pixel to a screen pixel, in percent.
int viewPercent(const View *v);
