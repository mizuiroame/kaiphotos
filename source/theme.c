#include "theme.h"

#include "lang.h"

#define RGB(r, g, b) ((uint32_t)(0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r)))

static const char *const NAMES[THEME_ACCENT_COUNT] = {N_("Turquoise"), N_("Sky blue"), N_("Pink"), N_("Green"),
                                                        N_("Amber"),     N_("Red"),      N_("Purple")};
static const uint32_t COLORS[THEME_ACCENT_COUNT] = {
    RGB(0x2F, 0xD0, 0xC4), RGB(0x4F, 0xC3, 0xF7), RGB(0xFF, 0x6B, 0x9A), RGB(0x3D, 0xD6, 0x8C),
    RGB(0xFF, 0xB8, 0x4D), RGB(0xFF, 0x5C, 0x5C), RGB(0xA7, 0x8B, 0xFA),
};

static int clean(int accent)
{
    return accent >= 0 && accent < THEME_ACCENT_COUNT ? accent : 0;
}

const char *themeAccentName(int accent)
{
    return T(NAMES[clean(accent)]);
}

uint32_t themeAccentColor(int accent)
{
    return COLORS[clean(accent)];
}
