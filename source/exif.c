#include "exif.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "civil.h"

#define ENTRIES_MAX 512
#define THUMB_MAX (256u << 10)

enum { TYPE_ASCII = 2, TYPE_SHORT = 3, TYPE_LONG = 4, TYPE_RATIONAL = 5 };

enum {
    TAG_MAKE = 0x010F,
    TAG_MODEL = 0x0110,
    TAG_ORIENTATION = 0x0112,
    TAG_DATE_TIME = 0x0132,
    TAG_THUMB_OFFSET = 0x0201,
    TAG_THUMB_SIZE = 0x0202,
    TAG_EXPOSURE = 0x829A,
    TAG_F_NUMBER = 0x829D,
    TAG_EXIF_IFD = 0x8769,
    TAG_GPS_IFD = 0x8825,
    TAG_ISO = 0x8827,
    TAG_DATE_ORIGINAL = 0x9003,
    TAG_OFFSET_ORIGINAL = 0x9011,
    TAG_FOCAL = 0x920A,
    TAG_LENS = 0xA434,
    GPS_LAT_REF = 1,
    GPS_LAT = 2,
    GPS_LON_REF = 3,
    GPS_LON = 4,
};

typedef struct {
    const uint8_t *data;
    size_t size;
    bool big;  // Motorola order.
} Tiff;

// What the lists say about other places and values to put together.
typedef struct {
    uint32_t exif_ifd, gps_ifd, thumb_offset, thumb_size;
    char date[24], date_original[24], offset[8];
    char lat_ref, lon_ref;
    double lat, lon;
    bool has_lat, has_lon;
} Found;

typedef struct {
    uint16_t tag, type;
    uint32_t count;
    const uint8_t *value;  // All of it is inside the data.
    size_t bytes;
} Entry;

static uint32_t u16(const Tiff *t, const uint8_t *p)
{
    return t->big ? (uint32_t)p[0] << 8 | p[1] : (uint32_t)p[1] << 8 | p[0];
}

static uint32_t u32(const Tiff *t, const uint8_t *p)
{
    return t->big ? u16(t, p) << 16 | u16(t, p + 2) : u16(t, p + 2) << 16 | u16(t, p);
}

static size_t typeSize(unsigned type)
{
    static const uint8_t SIZES[13] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};
    return type < sizeof(SIZES) ? SIZES[type] : 0;
}

// The entry at p (12 bytes that are there). False if its value isn't inside the data.
static bool readEntry(const Tiff *t, const uint8_t *p, Entry *e)
{
    e->tag = (uint16_t)u16(t, p);
    e->type = (uint16_t)u16(t, p + 2);
    e->count = u32(t, p + 4);
    size_t unit = typeSize(e->type);
    if (!unit || !e->count || e->count > t->size / unit)
        return false;
    e->bytes = unit * e->count;
    if (e->bytes <= 4) {
        e->value = p + 8;
        return true;
    }
    uint32_t offset = u32(t, p + 8);
    if (offset > t->size || e->bytes > t->size - offset)
        return false;
    e->value = t->data + offset;
    return true;
}

static uint32_t number(const Tiff *t, const Entry *e)
{
    return e->type == TYPE_SHORT ? u16(t, e->value) : e->type == TYPE_LONG ? u32(t, e->value) : 0;
}

static double rational(const Tiff *t, const Entry *e, uint32_t index)
{
    if (e->type != TYPE_RATIONAL || index >= e->count)
        return 0.0;
    uint32_t a = u32(t, e->value + index * 8), b = u32(t, e->value + index * 8 + 4);
    return b ? (double)a / b : 0.0;
}

// Text with only what can be shown: printable ASCII, and no spaces at its end.
static void text(const Entry *e, char *out, size_t size)
{
    if (e->type != TYPE_ASCII)
        return;
    size_t n = 0;
    for (size_t i = 0; i < e->bytes && n + 1 < size && e->value[i]; i++)
        if (e->value[i] >= 0x20 && e->value[i] < 0x7F)
            out[n++] = (char)e->value[i];
    while (n && out[n - 1] == ' ')
        n--;
    out[n] = '\0';
}

// Degrees, minutes and seconds. False if they aren't a place.
static bool degrees(const Tiff *t, const Entry *e, double limit, double *out)
{
    if (e->type != TYPE_RATIONAL || e->count < 3)
        return false;
    *out = rational(t, e, 0) + rational(t, e, 1) / 60.0 + rational(t, e, 2) / 3600.0;
    return isfinite(*out) && *out >= 0.0 && *out <= limit;
}

static void mainEntry(const Tiff *t, const Entry *e, ExifInfo *out, Found *f)
{
    switch (e->tag) {
    case TAG_MAKE: text(e, out->make, sizeof(out->make)); break;
    case TAG_MODEL: text(e, out->model, sizeof(out->model)); break;
    case TAG_ORIENTATION: {
        uint32_t v = number(t, e);
        if (v >= 1 && v <= 8)
            out->orientation = (int)v;
        break;
    }
    case TAG_DATE_TIME: text(e, f->date, sizeof(f->date)); break;
    case TAG_EXIF_IFD: f->exif_ifd = number(t, e); break;
    case TAG_GPS_IFD: f->gps_ifd = number(t, e); break;
    default: break;
    }
}

static void exifEntry(const Tiff *t, const Entry *e, ExifInfo *out, Found *f)
{
    switch (e->tag) {
    case TAG_EXPOSURE: out->exposure = rational(t, e, 0); break;
    case TAG_F_NUMBER: out->f_number = rational(t, e, 0); break;
    case TAG_FOCAL: out->focal_mm = rational(t, e, 0); break;
    case TAG_ISO: out->iso = number(t, e); break;
    case TAG_LENS: text(e, out->lens, sizeof(out->lens)); break;
    case TAG_DATE_ORIGINAL: text(e, f->date_original, sizeof(f->date_original)); break;
    case TAG_OFFSET_ORIGINAL: text(e, f->offset, sizeof(f->offset)); break;
    default: break;
    }
}

static void gpsEntry(const Tiff *t, const Entry *e, ExifInfo *out, Found *f)
{
    (void)out;
    switch (e->tag) {
    case GPS_LAT_REF: f->lat_ref = e->type == TYPE_ASCII ? (char)e->value[0] : 0; break;
    case GPS_LON_REF: f->lon_ref = e->type == TYPE_ASCII ? (char)e->value[0] : 0; break;
    case GPS_LAT: f->has_lat = degrees(t, e, 90.0, &f->lat); break;
    case GPS_LON: f->has_lon = degrees(t, e, 180.0, &f->lon); break;
    default: break;
    }
}

static void thumbEntry(const Tiff *t, const Entry *e, ExifInfo *out, Found *f)
{
    (void)out;
    if (e->tag == TAG_THUMB_OFFSET)
        f->thumb_offset = number(t, e);
    else if (e->tag == TAG_THUMB_SIZE)
        f->thumb_size = number(t, e);
}

typedef void (*EntryReader)(const Tiff *t, const Entry *e, ExifInfo *out, Found *f);

// Reads a list. Returns where the next one is, 0 for none.
static uint32_t readList(const Tiff *t, uint32_t at, EntryReader reader, ExifInfo *out, Found *f)
{
    if (at < 8 || at > t->size || t->size - at < 2)
        return 0;
    size_t count = u16(t, t->data + at), room = (t->size - at - 2) / 12;
    bool cut = count > room;
    if (cut)
        count = room;
    for (size_t i = 0; i < count && i < ENTRIES_MAX; i++) {
        Entry e;
        if (readEntry(t, t->data + at + 2 + i * 12, &e))
            reader(t, &e, out, f);
    }
    size_t end = at + 2 + count * 12;
    return cut || t->size - end < 4 ? 0 : u32(t, t->data + end);
}

// "2024:01:31 15:30:00". False if it isn't a date.
static bool parseDate(const char *s, int64_t *out)
{
    Civil c;
    if (sscanf(s, "%4d%*1[:-/.]%2d%*1[:-/.]%2d %2d:%2d:%2d", &c.year, &c.month, &c.day, &c.hour, &c.minute,
               &c.second) != 6 ||
        !civilValid(&c))
        return false;
    *out = civilSeconds(&c);
    return true;
}

// "+05:30". False if it isn't an offset.
static bool parseOffset(const char *s, int *minutes)
{
    char sign;
    int h, m;
    if (sscanf(s, "%c%2d:%2d", &sign, &h, &m) != 3 || (sign != '+' && sign != '-') || h < 0 || h > 14 || m < 0 ||
        m > 59)
        return false;
    *minutes = (h * 60 + m) * (sign == '-' ? -1 : 1);
    return true;
}

static void putTogether(const Tiff *t, const Found *f, ExifInfo *out)
{
    out->has_taken = parseDate(f->date_original, &out->taken) || parseDate(f->date, &out->taken);
    out->has_offset = out->has_taken && parseOffset(f->offset, &out->offset_minutes);
    if (f->has_lat && f->has_lon) {
        out->has_gps = true;
        out->latitude = f->lat_ref == 'S' ? -f->lat : f->lat;
        out->longitude = f->lon_ref == 'W' ? -f->lon : f->lon;
    }
    if (f->thumb_size >= 4 && f->thumb_size <= THUMB_MAX && f->thumb_offset <= t->size &&
        f->thumb_size <= t->size - f->thumb_offset) {
        out->thumb_offset = f->thumb_offset;
        out->thumb_size = f->thumb_size;
    }
}

bool exifParse(const uint8_t *data, size_t size, ExifInfo *out)
{
    memset(out, 0, sizeof(*out));
    out->orientation = 1;
    if (!data || size < 14 || size > UINT32_MAX)
        return false;
    Tiff t = {data, size, data[0] == 'M'};
    if ((memcmp(data, "II", 2) != 0 && memcmp(data, "MM", 2) != 0) || u16(&t, data + 2) != 42)
        return false;
    Found f = {0};
    uint32_t next = readList(&t, u32(&t, data + 4), mainEntry, out, &f);
    readList(&t, f.exif_ifd, exifEntry, out, &f);
    readList(&t, f.gps_ifd, gpsEntry, out, &f);
    readList(&t, next, thumbEntry, out, &f);
    putTogether(&t, &f, out);
    return true;
}
