#include "ui_common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lang.h"

#define PILL_TEXT 15
#define PILL_PAD 14
#define LINE_MAX_BYTES 512

Color g_accent = GFX_RGB(0x2F, 0xD0, 0xC4);

void uiDrawStar(float cx, float cy, float r, bool on, Color color)
{
    float x[10], y[10];
    for (int i = 0; i < 10; i++) {
        float angle = (float)i * (float)M_PI / 5.0f - (float)M_PI / 2.0f, radius = i % 2 ? r * 0.42f : r;
        x[i] = cx + cosf(angle) * radius;
        y[i] = cy + sinf(angle) * radius;
    }
    for (int i = 0; i < 10; i++) {
        int n = (i + 1) % 10;
        if (on)
            gfxTriangle(cx, cy, x[i], y[i], x[n], y[n], color);
        gfxLine(x[i], y[i], x[n], y[n], on ? 1.2f : 2.0f, color);  // Over the seams between triangles too.
    }
    if (on)
        for (int i = 0; i < 10; i++)
            gfxLine(cx, cy, x[i], y[i], 1.2f, color);
}

void uiDrawPictureIcon(float cx, float cy, float size, Color color)
{
    float w = size / 2, h = size * 0.38f, t = 2.5f;
    gfxLine(cx - w, cy - h, cx + w, cy - h, t, color);
    gfxLine(cx - w, cy + h, cx + w, cy + h, t, color);
    gfxLine(cx - w, cy - h, cx - w, cy + h, t, color);
    gfxLine(cx + w, cy - h, cx + w, cy + h, t, color);
    gfxLine(cx - w * 0.8f, cy + h * 0.6f, cx - w * 0.2f, cy - h * 0.1f, t, color);
    gfxLine(cx - w * 0.2f, cy - h * 0.1f, cx + w * 0.2f, cy + h * 0.5f, t, color);
    gfxLine(cx + w * 0.2f, cy + h * 0.5f, cx + w * 0.45f, cy + h * 0.1f, t, color);
    gfxLine(cx + w * 0.45f, cy + h * 0.1f, cx + w * 0.8f, cy + h * 0.6f, t, color);
    gfxArc(cx + w * 0.45f, cy - h * 0.45f, size * 0.07f, t, 0, 6.2832f, color);
}

void uiDrawFolderIcon(int x, int y, int w, int h, Color color)
{
    int tab = h / 5;
    gfxFillRoundRect(x, y, w * 45 / 100, tab * 2, tab / 2 + 1, color);
    gfxFillRoundRect(x, y + tab, w, h - tab, tab / 2 + 1, color);
}

int uiPillWidth(const char *label)
{
    return fontTextWidth(FONT_BOLD, PILL_TEXT, label) + 2 * PILL_PAD;
}

void uiDrawPill(int x, int y, const char *label, Color bg, Color fg)
{
    int w = uiPillWidth(label);
    gfxFillRoundRect(x, y, w, 30, 15, bg);
    fontDrawMiddle(FONT_BOLD, PILL_TEXT, x + PILL_PAD, (float)y + 15.0f, label, fg);
}

int uiDrawBackPill(int x, int y)
{
    const char *label = T("Back");
    int w = fontTextWidth(FONT_BOLD, 17, label) + 44;
    float mid = (float)y + 15.0f;
    gfxFillRoundRect(x, y, w, 30, 15, COLOR_SURFACE_HI);
    gfxTriangle((float)x + 12.0f, mid, (float)x + 21.0f, mid - 6.5f, (float)x + 21.0f, mid + 6.5f, COLOR_TEXT);
    fontDrawMiddle(FONT_BOLD, 17, x + 28, mid, label, COLOR_TEXT);
    return w;
}

size_t uiFitLine(FontFace face, const char *text, int px, int max_w)
{
    char line[LINE_MAX_BYTES];
    size_t length = strlen(text), best = 0, space = 0;
    if (length < sizeof(line) && fontTextWidth(face, px, text) <= max_w)
        return length;
    for (size_t i = 1; i < length && i < sizeof(line); i++) {
        if ((text[i] & 0xC0) == 0x80)
            continue;  // Inside a character.
        memcpy(line, text, i);
        line[i] = '\0';
        if (fontTextWidth(face, px, line) > max_w)
            break;
        best = i;
        if (text[i] == ' ')
            space = i;
    }
    return space ? space : best ? best : length;
}

static int drawLines(FontFace face, int px, int x, int y, int max_w, int line_h, int max_lines, const char *text,
                     Color color, bool centered)
{
    int lines = 0;
    while (*text && lines < max_lines) {
        size_t n = lines == max_lines - 1 ? strlen(text) : uiFitLine(face, text, px, max_w);
        char line[LINE_MAX_BYTES];
        snprintf(line, sizeof(line), "%.*s", (int)n, text);
        int w = fontTextWidth(face, px, line);
        int at = centered ? x - (w < max_w ? w : max_w) / 2 : x;
        fontDrawClipped(face, px, at, y + lines * line_h, max_w, line, color);
        text += n;
        while (*text == ' ')
            text++;
        lines++;
    }
    return lines;
}

int uiDrawWrapped(FontFace face, int px, int x, int y, int max_w, int line_h, int max_lines, const char *text,
                  Color color)
{
    return drawLines(face, px, x, y, max_w, line_h, max_lines, text, color, false);
}

int uiDrawWrappedCentered(FontFace face, int px, int cx, int y, int max_w, int line_h, int max_lines,
                          const char *text, Color color)
{
    return drawLines(face, px, cx, y, max_w, line_h, max_lines, text, color, true);
}
