// Colors, layout and small drawings shared by the views.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "font.h"
#include "gfx.h"

#define COLOR_BG GFX_RGB(0x12, 0x12, 0x14)
#define COLOR_SURFACE GFX_RGB(0x1C, 0x1C, 0x21)
#define COLOR_SURFACE_HI GFX_RGB(0x2C, 0x2C, 0x34)
// The accent color chosen in Settings; set at the start of each frame by uiDraw.
extern Color g_accent;
#define COLOR_ACCENT g_accent
#define COLOR_STAR GFX_RGB(0xFF, 0xD2, 0x4A)
#define COLOR_TEXT GFX_RGB(0xF2, 0xF2, 0xF5)
#define COLOR_DIM GFX_RGB(0xA4, 0xA4, 0xB0)
#define COLOR_FAINT GFX_RGB(0x5E, 0x5E, 0x6A)
#define COLOR_ERROR GFX_RGB(0xFF, 0x8A, 0x5C)

#define MARGIN 32
#define HEADER_H 64
#define FOOTER_Y 664

// A five-pointed star of radius r, filled when on.
void uiDrawStar(float cx, float cy, float r, bool on, Color color);
// A picture frame with hills, for photos that don't show.
void uiDrawPictureIcon(float cx, float cy, float size, Color color);
// A folder.
void uiDrawFolderIcon(int x, int y, int w, int h, Color color);

// A rounded label, 30 pixels high. Returns its width.
int uiPillWidth(const char *label);
void uiDrawPill(int x, int y, const char *label, Color bg, Color fg);
// "Back" with an arrow. Returns its width; the target is the caller's.
int uiDrawBackPill(int x, int y);

// How much of text goes on a line max_w wide: whole words when it has spaces,
// else as many characters as fit (Chinese, Japanese). In bytes.
size_t uiFitLine(FontFace face, const char *text, int px, int max_w);
// Text on up to max_lines lines from y, the last cut. Returns how many it took.
int uiDrawWrapped(FontFace face, int px, int x, int y, int max_w, int line_h, int max_lines, const char *text,
                  Color color);
// The same, each line centered on cx.
int uiDrawWrappedCentered(FontFace face, int px, int cx, int y, int max_w, int line_h, int max_lines,
                          const char *text, Color color);
