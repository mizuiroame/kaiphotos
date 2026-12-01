// Pictures: what a file is (by its first bytes, never by its name), the limits
// checked before anything is reserved for it, and decoding it, scaled or a part
// of it, into RGBA pixels. Photos are untrusted data: imgDecode is the only
// way in to the decoders.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define IMG_FILE_MAX (200u << 20)             // A file this big at most is read.
#define IMG_SIDE_MAX 32768                    // Pixels a side,
#define IMG_PIXELS_MAX (200u * 1000u * 1000u) // and in all.
#define IMG_COEFFICIENTS_MAX (384u << 20)     // A progressive JPEG's, all kept while it is decoded.
#define IMG_WHOLE_PIXELS_MAX (64u * 1000u * 1000u)  // Formats decoded whole: interlaced PNG, lossless WebP.
#define IMG_GIF_PIXELS_MAX (16u * 1000u * 1000u)
#define IMG_OUT_SIDE_MAX 4096                 // A decoded picture's side.
#define IMG_SCANS_MAX 500                     // A progressive JPEG's passes over its picture,
#define IMG_SCAN_PIXELS_MAX 6000000000ull     // and those passes times its pixels.

typedef enum {
    IMG_UNKNOWN,
    IMG_JPEG,
    IMG_PNG,
    IMG_WEBP,
    IMG_GIF,
    // Known, not shown yet:
    IMG_HEIC,
    IMG_AVIF,
    IMG_BMP,
    IMG_TIFF,  // And most RAW files.
    IMG_TYPE_COUNT,
} ImgType;

typedef enum {
    IMG_OK,
    IMG_ERR_READ,       // The file can't be read.
    IMG_ERR_FORMAT,     // Not a picture, or a kind not shown yet.
    IMG_ERR_DAMAGED,
    IMG_ERR_TOO_BIG,    // Over the limits.
    IMG_ERR_MEMORY,
    IMG_ERR_CANCELLED,  // Nobody wants it any more.
    IMG_ERROR_COUNT,
} ImgError;

typedef struct {
    ImgType type;
    int w, h;              // As stored: the orientation isn't applied.
    bool progressive;      // A JPEG in passes.
    bool interlaced;       // A PNG.
    bool lossless;         // A WebP.
    bool alpha;
    bool animated;         // Its first picture is the one shown.
    uint64_t coefficients; // Bytes a progressive JPEG keeps while it's decoded.
    size_t exif_offset, exif_size;    // Its EXIF data (a TIFF header on), 0 size for none.
    size_t frame_offset, frame_size;  // An animated WebP's first picture, 0 size for the whole file.
} ImgInfo;

// What to decode: the whole picture inside max_w x max_h; or, with cover, the
// middle of it that fills them; or, with rw > 0, that part of it at 1/denom.
// Pictures are never made bigger.
typedef struct {
    int max_w, max_h;
    bool cover;
    int rx, ry, rw, rh, denom;    // rx and ry are brought down to a multiple of 8.
    const volatile bool *cancel;  // Looked at while decoding; NULL for none.
    uint64_t time_limit_ms;       // Given up after this long; 0 for IMG_TIME_LIMIT_MS.
} ImgRequest;

#define IMG_TIME_LIMIT_MS 30000u

typedef struct {
    uint32_t *px;                      // w x h, 0xAABBGGRR, opaque. Free it.
    int w, h;
    int src_x, src_y, src_w, src_h;    // The part of the picture it shows.
} ImgPixels;

// What the data is. With only a file's start, IMG_ERR_DAMAGED can mean its
// size comes later: try again with more.
ImgError imgProbe(const uint8_t *data, size_t size, ImgInfo *out);
// True for the kinds imgDecode shows.
bool imgTypeShown(ImgType type);
// "JPEG", "PNG"... Not translated.
const char *imgTypeName(ImgType type);

// IMG_OK if a picture is within the limits; peak: about how much memory
// decoding it takes, the file's own bytes aside.
ImgError imgCheckLimits(const ImgInfo *info, const ImgRequest *request, uint64_t *peak);

// The part of the picture a request shows and the size it comes out at.
typedef struct {
    int x, y, w, h;    // Of the picture as stored.
    int out_w, out_h;  // At most w x h.
} ImgPlan;
bool imgPlan(const ImgInfo *info, const ImgRequest *request, ImgPlan *out);

ImgError imgDecode(const uint8_t *data, size_t size, const ImgRequest *request, ImgPixels *out);
void imgPixelsFree(ImgPixels *px);

// A JPEG file of the pixels (the thumbnails' cache). Free *out with free(). False on failure.
bool imgEncodeJpeg(const uint32_t *px, int w, int h, int quality, uint8_t **out, size_t *size);

// A clock that only goes forward.
uint64_t imgNowMs(void);
