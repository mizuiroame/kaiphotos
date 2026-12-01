// The grids' geometry.
#include <string.h>

#include "check.h"
#include "gridlayout.h"

static void testPlaces(void)
{
    Grid g;
    GridSpec specs[] = {{5, 4, 40, 0, 1, 1}, {0, 4, 40, 0, 1, 1}, {9, 4, 40, 0, 1, 1}};
    CHECK(gridBuild(&g, 400, 8, specs, 3) && g.section_count == 2 && g.count == 14);
    int x, y, w, h;
    gridCell(&g, 0, &x, &y, &w, &h);
    CHECK(x == 0 && y == 40 && w == 94 && h == 94);
    gridCell(&g, 4, &x, &y, &w, &h);
    CHECK(x == 0 && y == 40 + 94 + 8);
    gridCell(&g, 5, &x, &y, &w, &h);
    int second = y;
    CHECK(x == 0 && g.sections[1].cells_y == second && gridSection(&g, 5) == 1 && gridSection(&g, 4) == 0);
    gridCell(&g, 99, &x, &y, &w, &h);
    CHECK(w == 0);
    // No two cells overlap, and all are inside.
    for (size_t a = 0; a < g.count; a++) {
        int ax, ay, aw, ah;
        gridCell(&g, a, &ax, &ay, &aw, &ah);
        CHECK(ax >= 0 && ax + aw <= 400 && ay >= 0 && ay + ah <= g.height);
        for (size_t b = a + 1; b < g.count; b++) {
            gridCell(&g, b, &x, &y, &w, &h);
            CHECK(ax + aw <= x || x + w <= ax || ay + ah <= y || y + h <= ay);
        }
    }
    gridFree(&g);
    GridSpec caption = {3, 3, 0, 50, 4, 3};
    CHECK(gridBuild(&g, 316, 8, &caption, 1));
    gridCell(&g, 1, &x, &y, &w, &h);
    CHECK(w == 100 && h == 125 && x == 108 && y == 0);
    gridFree(&g);
    CHECK(gridBuild(&g, 400, 8, NULL, 0) && g.height == 0 && gridMove(&g, 5, 1, 1) == 0 && gridScrollTo(&g, 0, 50, 100) == 0);
    gridFree(&g);
}

static void testMoves(void)
{
    Grid g;
    GridSpec specs[] = {{5, 4, 40, 0, 1, 1}, {9, 4, 40, 0, 1, 1}, {2, 2, 0, 0, 1, 1}};
    CHECK(gridBuild(&g, 400, 8, specs, 3));
    CHECK(gridMove(&g, 0, -1, 0) == 0 && gridMove(&g, 0, 1, 0) == 1 && gridMove(&g, 15, 1, 0) == 15);
    CHECK(gridMove(&g, 0, 0, 1) == 4);
    CHECK(gridMove(&g, 2, 0, 1) == 4);   // The last row is shorter: its last cell.
    CHECK(gridMove(&g, 4, 0, 1) == 5);   // Into the next section.
    CHECK(gridMove(&g, 7, 0, -1) == 4);  // Back up into the shorter row.
    CHECK(gridMove(&g, 11, 0, 1) == 13 && gridMove(&g, 13, 0, 1) == 14 && gridMove(&g, 8, 0, -1) == 4);
    CHECK(gridMove(&g, 15, 0, 1) == 15 && gridMove(&g, 1, 0, -1) == 1 && gridMove(&g, 999, 0, 0) == 15);
    // From anywhere, going down ends at the end, and up at the start.
    for (size_t cell = 0; cell < g.count; cell++) {
        size_t at = cell;
        for (int i = 0; i < 30; i++)
            at = gridMove(&g, at, 0, 1);
        CHECK(gridSection(&g, at) == 2);
        for (int i = 0; i < 30; i++)
            at = gridMove(&g, at, 0, -1);
        CHECK(at < 4);
    }
    gridFree(&g);
}

static void testScroll(void)
{
    Grid g;
    GridSpec specs[] = {{50, 5, 40, 0, 1, 1}, {50, 5, 40, 0, 1, 1}};
    CHECK(gridBuild(&g, 500, 10, specs, 2));
    size_t first, last;
    gridVisible(&g, 0, 300, &first, &last);
    CHECK(first == 0 && last == 14);
    for (int top = 0; top < g.height; top += 33) {  // What's said to be in view is what overlaps.
        gridVisible(&g, top, 300, &first, &last);
        for (size_t cell = 0; cell < g.count; cell++) {
            int x, y, w, h;
            gridCell(&g, cell, &x, &y, &w, &h);
            bool overlaps = y < top + 300 && y + h > top;
            if (overlaps)
                CHECK(cell >= first && cell <= last);
        }
        CHECK(first > last || last - first < 35);
    }
    for (size_t cell = 0; cell < g.count; cell++)
        for (int top = 0; top < g.height; top += 170) {
            int x, y, w, h, to = gridScrollTo(&g, cell, top, 300);
            gridCell(&g, cell, &x, &y, &w, &h);
            CHECK(y >= to && y + h <= to + 300 && to >= 0 && to <= gridMaxScroll(&g, 300));
        }
    CHECK(gridScrollTo(&g, 0, 500, 300) == 0);  // Its section's text too.
    gridVisible(&g, 100000, 300, &first, &last);
    CHECK(first > last);
    gridFree(&g);
}

void testGrid(void)
{
    testPlaces();
    testMoves();
    testScroll();
}
