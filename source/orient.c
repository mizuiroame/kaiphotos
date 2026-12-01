#include "orient.h"

int orientClean(int orientation)
{
    return orientation >= 1 && orientation <= 8 ? orientation : 1;
}

bool orientSwaps(int orientation)
{
    return orientation >= 5 && orientation <= 8;
}

void orientToUpright(int orientation, float w, float h, float x, float y, float *ux, float *uy)
{
    switch (orientClean(orientation)) {
    case 1: *ux = x, *uy = y; break;
    case 2: *ux = w - x, *uy = y; break;
    case 3: *ux = w - x, *uy = h - y; break;
    case 4: *ux = x, *uy = h - y; break;
    case 5: *ux = y, *uy = x; break;
    case 6: *ux = h - y, *uy = x; break;
    case 7: *ux = h - y, *uy = w - x; break;
    default: *ux = y, *uy = w - x; break;
    }
}

void orientToStored(int orientation, float w, float h, float ux, float uy, float *x, float *y)
{
    switch (orientClean(orientation)) {
    case 1: *x = ux, *y = uy; break;
    case 2: *x = w - ux, *y = uy; break;
    case 3: *x = w - ux, *y = h - uy; break;
    case 4: *x = ux, *y = h - uy; break;
    case 5: *x = uy, *y = ux; break;
    case 6: *x = uy, *y = h - ux; break;
    case 7: *x = w - uy, *y = h - ux; break;
    default: *x = w - uy, *y = ux; break;
    }
}

int orientTurned(int orientation)
{
    // What each becomes after a quarter turn clockwise (checked against the two above in the tests).
    static const int NEXT[9] = {0, 6, 7, 8, 5, 2, 3, 4, 1};
    return NEXT[orientClean(orientation)];
}
