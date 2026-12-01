// A photo's EXIF data: what the app uses of it, read from its TIFF header on.
// Untrusted: every offset is checked, every list is bounded, and nothing is
// followed twice. GPS is read into memory for the info panel only, and never
// kept on the card.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EXIF_TEXT_MAX 64

typedef struct {
    int orientation;           // 1 to 8.
    bool has_taken;
    int64_t taken;             // The wall clock where it was taken (civil.h).
    bool has_offset;
    int offset_minutes;        // That clock's, east of UTC.
    char make[EXIF_TEXT_MAX], model[EXIF_TEXT_MAX], lens[EXIF_TEXT_MAX];
    double exposure;           // Seconds; 0: not said, like the rest.
    double f_number;
    double focal_mm;
    unsigned iso;
    bool has_gps;
    double latitude, longitude;
    size_t thumb_offset, thumb_size;  // The JPEG thumbnail in the data, 0 size for none.
} ExifInfo;

// False if the data isn't EXIF at all; out is then as for a photo without any.
bool exifParse(const uint8_t *data, size_t size, ExifInfo *out);
