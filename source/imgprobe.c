// What a file is, its size and where its EXIF data is, from its first bytes.
// Everything read is checked against the data's end first.
#include <string.h>

#include "img.h"

#define JPEG_SEGMENTS_MAX 4096
#define CHUNKS_MAX 4096
#define JPEG_COMPONENTS_MAX 4

static uint32_t be16(const uint8_t *p)
{
    return (uint32_t)p[0] << 8 | p[1];
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[1] << 8 | p[0];
}

static uint32_t le24(const uint8_t *p)
{
    return (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[3] << 24 | le24(p);
}

static ImgError checkSize(const ImgInfo *info)
{
    return info->w > 0 && info->h > 0 ? IMG_OK : IMG_ERR_DAMAGED;
}

// --- JPEG ---

// The size, and what a progressive one keeps, from its frame header (after the marker's length).
static ImgError jpegFrame(const uint8_t *p, size_t n, uint8_t marker, ImgInfo *out)
{
    if (n < 6)
        return IMG_ERR_DAMAGED;
    if (p[0] != 8)
        return IMG_ERR_FORMAT;  // 12 bits: not decoded here.
    out->h = (int)be16(p + 1);
    out->w = (int)be16(p + 3);
    int components = p[5];
    if (components < 1 || components > JPEG_COMPONENTS_MAX || n < 6 + 3u * (size_t)components)
        return IMG_ERR_DAMAGED;
    out->progressive = marker == 0xC2 || marker == 0xCA;
    uint32_t hmax = 1, vmax = 1;
    for (int i = 0; i < components; i++) {
        uint32_t h = p[7 + i * 3] >> 4, v = p[7 + i * 3] & 15;
        if (h < 1 || h > 4 || v < 1 || v > 4)
            return IMG_ERR_DAMAGED;
        hmax = h > hmax ? h : hmax;
        vmax = v > vmax ? v : vmax;
    }
    for (int i = 0; i < components; i++) {  // Whole MCUs of 64 coefficients of 2 bytes.
        uint32_t h = p[7 + i * 3] >> 4, v = p[7 + i * 3] & 15;
        uint64_t across = ((uint64_t)out->w + 8 * hmax - 1) / (8 * hmax) * h;
        uint64_t down = ((uint64_t)out->h + 8 * vmax - 1) / (8 * vmax) * v;
        out->coefficients += across * down * 128;
    }
    return checkSize(out);
}

static bool jpegIsFrame(uint8_t marker)
{
    return marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
}

static ImgError probeJpeg(const uint8_t *data, size_t size, ImgInfo *out)
{
    out->type = IMG_JPEG;
    size_t at = 2;
    for (int i = 0; i < JPEG_SEGMENTS_MAX; i++) {
        if (at + 4 > size || data[at] != 0xFF)
            return IMG_ERR_DAMAGED;
        uint8_t marker = data[at + 1];
        if (marker == 0xFF) {  // Fill.
            at++;
            continue;
        }
        if (marker == 0xD9 || marker == 0xDA)
            return IMG_ERR_DAMAGED;  // The picture starts or ends with no size said.
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {  // No length.
            at += 2;
            continue;
        }
        size_t length = be16(data + at + 2);
        if (length < 2)
            return IMG_ERR_DAMAGED;
        const uint8_t *body = data + at + 4;
        size_t have = size - (at + 4), n = length - 2;
        if (jpegIsFrame(marker)) {
            bool known = marker <= 0xC2 || marker == 0xC9 || marker == 0xCA;
            return !known ? IMG_ERR_FORMAT : jpegFrame(body, n < have ? n : have, marker, out);
        }
        if (marker == 0xE1 && !out->exif_size && n > 6 && n <= have && memcmp(body, "Exif\0\0", 6) == 0) {
            out->exif_offset = at + 10;
            out->exif_size = n - 6;
        }
        at += 2 + length;
    }
    return IMG_ERR_DAMAGED;
}

// --- PNG ---

static ImgError probePng(const uint8_t *data, size_t size, ImgInfo *out)
{
    out->type = IMG_PNG;
    if (size < 33 || be32(data + 8) != 13 || memcmp(data + 12, "IHDR", 4) != 0)
        return IMG_ERR_DAMAGED;
    uint32_t w = be32(data + 16), h = be32(data + 20);
    if (w > INT32_MAX || h > INT32_MAX)
        return IMG_ERR_DAMAGED;
    out->w = (int)w;
    out->h = (int)h;
    out->alpha = (data[25] & 4) != 0;
    out->interlaced = data[28] != 0;
    size_t at = 33;
    for (int i = 0; i < CHUNKS_MAX && size - at >= 12; i++) {
        size_t n = be32(data + at);
        const uint8_t *name = data + at + 4;
        if (n > size - at - 12 || memcmp(name, "IDAT", 4) == 0)
            break;  // EXIF after the picture isn't looked for.
        if (memcmp(name, "tRNS", 4) == 0)
            out->alpha = true;
        else if (memcmp(name, "acTL", 4) == 0)
            out->animated = true;
        else if (memcmp(name, "eXIf", 4) == 0 && n > 8 && !out->exif_size) {
            out->exif_offset = at + 8;
            out->exif_size = n;
        }
        at += n + 12;
    }
    return checkSize(out);
}

// --- WebP ---

// The size of a VP8 or VP8L bitstream.
static bool webpFrame(const uint8_t *name, const uint8_t *body, size_t n, ImgInfo *out)
{
    if (memcmp(name, "VP8 ", 4) == 0 && n >= 10 && body[3] == 0x9D && body[4] == 0x01 && body[5] == 0x2A) {
        out->w = (int)(le16(body + 6) & 0x3FFF);
        out->h = (int)(le16(body + 8) & 0x3FFF);
        return true;
    }
    if (memcmp(name, "VP8L", 4) == 0 && n >= 5 && body[0] == 0x2F) {
        uint32_t bits = le32(body + 1);
        out->w = (int)(bits & 0x3FFF) + 1;
        out->h = (int)(bits >> 14 & 0x3FFF) + 1;
        out->alpha = out->alpha || (bits >> 28 & 1);
        out->lossless = true;
        return true;
    }
    return false;
}

// The first picture of an animation: ANMF's chunks after its 16 bytes.
static bool webpAnimation(const uint8_t *data, size_t at, size_t n, size_t have, ImgInfo *out)
{
    if (n < 24 || have < 24)
        return false;
    size_t end = at + (n < have ? n : have), sub = at + 16;
    out->frame_offset = sub;
    out->frame_size = n - 16;
    for (int i = 0; i < 8 && end - sub >= 8; i++) {
        size_t sn = le32(data + sub + 4);
        size_t left = end - sub - 8;
        if (webpFrame(data + sub, data + sub + 8, sn < left ? sn : left, out))
            return true;
        if (memcmp(data + sub, "ALPH", 4) == 0)
            out->alpha = true;
        sn += sn & 1;
        if (sn > left)
            return false;
        sub += 8 + sn;
    }
    return false;
}

static ImgError probeWebp(const uint8_t *data, size_t size, ImgInfo *out)
{
    out->type = IMG_WEBP;
    size_t at = 12;
    bool found = false;
    for (int i = 0; i < CHUNKS_MAX && at <= size && size - at >= 8; i++) {
        size_t n = le32(data + at + 4), left = size - at - 8;
        const uint8_t *body = data + at + 8;
        if (memcmp(data + at, "VP8X", 4) == 0 && n >= 10 && left >= 10) {
            out->alpha = (body[0] & 0x10) != 0;
            out->animated = (body[0] & 0x02) != 0;
            out->w = (int)le24(body + 4) + 1;
            out->h = (int)le24(body + 7) + 1;
        } else if (memcmp(data + at, "ANMF", 4) == 0 && !found) {
            found = webpAnimation(data, at + 8, n, left, out);
        } else if (memcmp(data + at, "EXIF", 4) == 0 && n <= left && n > 8) {
            bool named = n > 14 && memcmp(body, "Exif\0\0", 6) == 0;
            out->exif_offset = at + 8 + (named ? 6 : 0);
            out->exif_size = n - (named ? 6 : 0);
        } else if (!found && !out->animated) {
            found = webpFrame(data + at, body, n < left ? n : left, out);
        }
        n += n & 1;
        if (n > left)
            break;
        at += 8 + n;
    }
    return found ? checkSize(out) : IMG_ERR_DAMAGED;
}

// --- The rest ---

static ImgError probeGif(const uint8_t *data, size_t size, ImgInfo *out)
{
    out->type = IMG_GIF;
    if (size < 13)
        return IMG_ERR_DAMAGED;
    out->w = (int)le16(data + 6);
    out->h = (int)le16(data + 8);
    out->alpha = true;
    return checkSize(out);
}

// HEIC and AVIF: the brands in their ftyp box.
static ImgType boxType(const uint8_t *data, size_t size)
{
    size_t n = be32(data);
    if (n > size)
        n = size;
    ImgType type = IMG_UNKNOWN;
    for (size_t at = 8; at + 4 <= n && at < 256; at += at == 8 ? 8 : 4) {
        if (memcmp(data + at, "avif", 4) == 0 || memcmp(data + at, "avis", 4) == 0)
            return IMG_AVIF;
        if (memcmp(data + at, "hei", 3) == 0 || memcmp(data + at, "hev", 3) == 0 || memcmp(data + at, "mif1", 4) == 0 ||
            memcmp(data + at, "msf1", 4) == 0)
            type = IMG_HEIC;
    }
    return type;
}

ImgError imgProbe(const uint8_t *data, size_t size, ImgInfo *out)
{
    memset(out, 0, sizeof(*out));
    if (!data || size < 12)
        return IMG_ERR_FORMAT;
    if (data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
        return probeJpeg(data, size, out);
    if (memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0)
        return probePng(data, size, out);
    if (memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WEBP", 4) == 0)
        return probeWebp(data, size, out);
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0)
        return probeGif(data, size, out);
    if (memcmp(data + 4, "ftyp", 4) == 0)
        out->type = boxType(data, size);
    else if (data[0] == 'B' && data[1] == 'M')
        out->type = IMG_BMP;
    else if (memcmp(data, "II*\0", 4) == 0 || memcmp(data, "MM\0*", 4) == 0)
        out->type = IMG_TIFF;
    return IMG_ERR_FORMAT;
}

bool imgTypeShown(ImgType type)
{
    return type == IMG_JPEG || type == IMG_PNG || type == IMG_WEBP || type == IMG_GIF;
}

const char *imgTypeName(ImgType type)
{
    static const char *const NAMES[IMG_TYPE_COUNT] = {"?", "JPEG", "PNG", "WebP", "GIF", "HEIC", "AVIF", "BMP", "TIFF"};
    return type >= 0 && type < IMG_TYPE_COUNT ? NAMES[type] : NAMES[0];
}
