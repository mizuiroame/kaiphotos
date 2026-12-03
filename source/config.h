// Settings kept on the card, in settings.txt in KaiPhotos' folder: one
// "key=value" per line, as KaiPlayer keeps its own.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "photoindex.h"

#define CONFIG_BACKGROUND_MAX 128
#define CONFIG_DEFAULT_LIBRARY "sdmc:/photos"

typedef enum { QUALITY_SCREEN, QUALITY_BEST, QUALITY_COUNT } ViewQuality;

typedef struct {
    char library[PHOTO_PATH_MAX];  // The photos' folder; "" until one is chosen.
    char copy_folder[PHOTO_PATH_MAX];  // Where copies go on the card; "": KaiPhotos in the library.
    int accent;                 // Theme accent, see theme.h.
    char background[CONFIG_BACKGROUND_MAX];  // An image in the Backgrounds folder; empty for none.
    int background_blur;        // BackgroundBlur.
    bool clock_24h;             // 21:47 rather than 9:47 PM.
    char language[64];          // Its id: "en", "es", or a file in config/lang; "" is English.
    char language_name[64];     // Its name, as Settings shows it (not kept: set at start).
    int order;                  // PhotoOrder.
    int group;                  // PhotoGroup.
    int grid_size;              // 0 small to 2 big.
    int show_seconds;           // The slideshow's: each photo's time,
    int show_order;             // ShowOrder,
    int show_transition;        // ShowTransition,
    bool show_landscape;        // and only photos wider than they're high.
    int quality;                // ViewQuality.
    bool show_gps;              // The info panel says where a photo was taken.
    int cache_mb;               // The thumbnails' limit; 0 keeps none.
    int captures;               // CaptureShow (capture.h): where the console's captures show.
    bool captures_memory;       // Also those in the console's memory (capsmem.h); off by default.
    bool update_check;          // Look for a new version once a day.
    int64_t update_checked;     // When it last looked (seconds since 1970), 0 never.
    char update_tag[32];        // The newer version it found ("v0.2.0"), "" none.
} Config;

void configDefaults(Config *c);
// Reads folder/settings.txt over the defaults; a missing file leaves them.
void configLoad(Config *c, const char *folder);
bool configSave(const Config *c, const char *folder);

// The next of the choices, from value by delta, around.
int configShowSecondsStep(int seconds, int delta);
int configCacheStep(int mb, int delta);
