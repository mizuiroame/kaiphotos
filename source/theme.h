// Accent colors.
#pragma once

#include <stdint.h>

#define THEME_ACCENT_COUNT 6

const char *themeAccentName(int accent);
// The accent color (0xAABBGGRR); the first for one out of range.
uint32_t themeAccentColor(int accent);
