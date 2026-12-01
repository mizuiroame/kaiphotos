#include "gridlayout.h"

#include <stdlib.h>
#include <string.h>

#define SECTION_GAP 14
#define BOTTOM 16

static size_t rowsOf(const GridSection *s)
{
    return (s->count + (size_t)s->columns - 1) / (size_t)s->columns;
}

bool gridBuild(Grid *g, int width, int gap, const GridSpec *specs, size_t spec_count)
{
    memset(g, 0, sizeof(*g));
    g->width = width;
    g->gap = gap;
    if (!spec_count)
        return true;
    g->sections = malloc(spec_count * sizeof(*g->sections));
    if (!g->sections)
        return false;
    int y = 0;
    for (size_t i = 0; i < spec_count; i++) {
        const GridSpec *spec = &specs[i];
        if (!spec->count || spec->columns < 1)
            continue;
        GridSection *s = &g->sections[g->section_count];
        *s = (GridSection){.first = g->count, .count = spec->count, .columns = spec->columns};
        if (g->section_count)
            y += SECTION_GAP;
        s->y = y;
        s->cells_y = y + spec->head;
        s->cell_w = (width - gap * (spec->columns - 1)) / spec->columns;
        s->cell_h = s->cell_w * spec->shape_h / spec->shape_w + spec->extra;
        y = s->cells_y + (int)rowsOf(s) * (s->cell_h + gap) - gap;
        g->count += spec->count;
        g->section_count++;
    }
    g->height = g->section_count ? y + BOTTOM : 0;
    return true;
}

void gridFree(Grid *g)
{
    free(g->sections);
    memset(g, 0, sizeof(*g));
}

size_t gridSection(const Grid *g, size_t cell)
{
    size_t lo = 0, hi = g->section_count;
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        if (g->sections[mid].first <= cell)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

void gridCell(const Grid *g, size_t cell, int *x, int *y, int *w, int *h)
{
    *x = *y = *w = *h = 0;
    if (cell >= g->count)
        return;
    const GridSection *s = &g->sections[gridSection(g, cell)];
    size_t in = cell - s->first;
    *x = (int)(in % (size_t)s->columns) * (s->cell_w + g->gap);
    *y = s->cells_y + (int)(in / (size_t)s->columns) * (s->cell_h + g->gap);
    *w = s->cell_w;
    *h = s->cell_h;
}

static int clampInt(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

// The section's rows that overlap from top to bottom, as cells.
static bool sectionVisible(const Grid *g, const GridSection *s, int top, int bottom, size_t *first, size_t *last)
{
    int step = s->cell_h + g->gap, rows = (int)rowsOf(s);
    int end = s->cells_y + rows * step - g->gap;
    if (end <= top || s->cells_y >= bottom)
        return false;
    int row0 = clampInt((top - s->cells_y) / step, 0, rows - 1);
    int row1 = clampInt((bottom - 1 - s->cells_y) / step, 0, rows - 1);
    size_t a = (size_t)row0 * (size_t)s->columns, b = (size_t)(row1 + 1) * (size_t)s->columns - 1;
    *first = s->first + a;
    *last = s->first + (b < s->count ? b : s->count - 1);
    return true;
}

void gridVisible(const Grid *g, int top, int height, size_t *first, size_t *last)
{
    *first = 1;
    *last = 0;
    for (size_t i = 0; i < g->section_count; i++) {
        size_t a, b;
        if (g->sections[i].y >= top + height)
            break;
        if (!sectionVisible(g, &g->sections[i], top, top + height, &a, &b))
            continue;
        if (*first > *last)
            *first = a;
        *last = b;
    }
}

static size_t moveUp(const Grid *g, size_t cell)
{
    size_t i = gridSection(g, cell);
    const GridSection *s = &g->sections[i];
    size_t in = cell - s->first, column = in % (size_t)s->columns;
    if (in >= (size_t)s->columns)
        return cell - (size_t)s->columns;
    if (i == 0)
        return cell;
    const GridSection *p = &g->sections[i - 1];  // Its last row, at the same place across.
    size_t across = column * (size_t)p->columns / (size_t)s->columns;
    size_t row = (rowsOf(p) - 1) * (size_t)p->columns;
    return p->first + (row + across < p->count ? row + across : p->count - 1);
}

static size_t moveDown(const Grid *g, size_t cell)
{
    size_t i = gridSection(g, cell);
    const GridSection *s = &g->sections[i];
    size_t in = cell - s->first, column = in % (size_t)s->columns;
    if (in + (size_t)s->columns < s->count)
        return cell + (size_t)s->columns;
    if (in / (size_t)s->columns + 1 < rowsOf(s))
        return s->first + s->count - 1;  // The last row is shorter.
    if (i + 1 >= g->section_count)
        return cell;
    const GridSection *n = &g->sections[i + 1];
    size_t across = column * (size_t)n->columns / (size_t)s->columns;
    return n->first + (across < n->count ? across : n->count - 1);
}

size_t gridMove(const Grid *g, size_t cell, int dx, int dy)
{
    if (!g->count)
        return 0;
    if (cell >= g->count)
        cell = g->count - 1;
    if (dx < 0 && cell > 0)
        cell--;
    if (dx > 0 && cell + 1 < g->count)
        cell++;
    if (dy < 0)
        cell = moveUp(g, cell);
    if (dy > 0)
        cell = moveDown(g, cell);
    return cell;
}

int gridMaxScroll(const Grid *g, int height)
{
    return g->height > height ? g->height - height : 0;
}

int gridScrollTo(const Grid *g, size_t cell, int top, int height)
{
    if (cell < g->count) {
        int x, y, w, h;
        gridCell(g, cell, &x, &y, &w, &h);
        const GridSection *s = &g->sections[gridSection(g, cell)];
        int from = cell - s->first < (size_t)s->columns ? s->y : y - g->gap;
        int to = y + h + g->gap;
        if (to - top > height)
            top = to - height;
        if (from < top)
            top = from;
    }
    return clampInt(top, 0, gridMaxScroll(g, height));
}
