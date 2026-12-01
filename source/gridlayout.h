// Where everything in a grid goes: sections, each a line of text and rows of
// cells under it. Pure geometry, in layout pixels from the grid's top, with
// nothing about what the cells are: the grids draw and scroll with it.
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    size_t first, count;  // Of the grid's cells.
    int y;                // Where its line of text starts,
    int cells_y;          // and its first row.
    int columns, cell_w, cell_h;
} GridSection;

typedef struct {
    GridSection *sections;
    size_t section_count;
    size_t count;         // Cells.
    int width, gap;
    int height;           // All of it.
} Grid;

// A section to lay out. head: its line of text's height, 0 for none. extra: a
// cell's height besides its width's shape (a caption).
typedef struct {
    size_t count;
    int columns;
    int head, extra;
    int shape_w, shape_h;  // The cell's shape (1 : 1, 4 : 3).
} GridSpec;

bool gridBuild(Grid *g, int width, int gap, const GridSpec *specs, size_t spec_count);
void gridFree(Grid *g);
// The cell's section, and its place.
size_t gridSection(const Grid *g, size_t cell);
void gridCell(const Grid *g, size_t cell, int *x, int *y, int *w, int *h);
// The cells in view from top, height high, are first to last (none: first > last).
void gridVisible(const Grid *g, int top, int height, size_t *first, size_t *last);
// The cell one up, down, left or right of cell; cell itself at an end.
size_t gridMove(const Grid *g, size_t cell, int dx, int dy);
// Scrolled from top so that the cell (its section's text too, on the first row) is in view.
int gridScrollTo(const Grid *g, size_t cell, int top, int height);
// The furthest it scrolls.
int gridMaxScroll(const Grid *g, int height);
