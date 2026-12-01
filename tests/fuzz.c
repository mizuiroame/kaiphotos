// Fuzzes what reads untrusted files: mutations of the fixtures (and of
// tests/corpus, cases that once broke) with a fixed seed, under ASan and UBSan.
//   fuzz FIXTURES FORMAT N [SEED]   FORMAT: exif probe jpeg png webp gif index all
// Each case has a time limit; the slowest is printed. A case that breaks is in
// fuzz_last.bin, written before it is tried when KAIPHOTOS_FUZZ_KEEP is set, and
// can always be made again from the seed and its number.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <zlib.h>

#include "exif.h"
#include "img.h"
#include "photoindex.h"

#define SEEDS_MAX 64
#define SEED_BYTES_MAX (160u << 10)
#define SLOW_MS 4000
#define CASE_PIXELS_MAX 4000000  // Bigger sizes are checked, not decoded: they'd only take long.

typedef struct {
    uint8_t *data;
    size_t size;
} Seed;

static uint64_t g_random;
static double g_slowest;

static uint32_t next(void)
{
    g_random ^= g_random << 13;
    g_random ^= g_random >> 7;
    g_random ^= g_random << 17;
    return (uint32_t)(g_random >> 32);
}

static double nowMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static void loadSeeds(const char *folder, const char *const *ends, Seed *seeds, int *count)
{
    DIR *dir = opendir(folder);
    struct dirent *entry;
    while (dir && (entry = readdir(dir)) != NULL && *count < SEEDS_MAX) {
        const char *name = entry->d_name;
        size_t n = strlen(name);
        bool wanted = false;
        for (int i = 0; ends[i]; i++)
            wanted = wanted || (n > strlen(ends[i]) && strcmp(name + n - strlen(ends[i]), ends[i]) == 0);
        if (!wanted || strncmp(name, "big.", 4) == 0)
            continue;
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", folder, name);
        FILE *f = fopen(path, "rb");
        if (!f)
            continue;
        Seed *s = &seeds[*count];
        s->data = malloc(SEED_BYTES_MAX);
        s->size = fread(s->data, 1, SEED_BYTES_MAX, f);
        fclose(f);
        if (s->size > 0)
            (*count)++;
    }
    if (dir)
        closedir(dir);
}

static const uint8_t TOUCHY[] = {0x00, 0x01, 0x7F, 0x80, 0xFF, 0xFE, 0x10, 0x40};

// One to eight changes; most near the start, where the headers are.
static size_t mutate(uint8_t *p, size_t size, const Seed *other)
{
    int changes = 1 + (int)(next() % 8);
    for (int i = 0; i < changes && size > 4; i++) {
        size_t range = next() % 3 ? (size < 700 ? size : 700) : size, at = next() % range;
        switch (next() % 8) {
        case 0: p[at] ^= (uint8_t)(1u << (next() % 8)); break;
        case 1: p[at] = (uint8_t)next(); break;
        case 2: p[at] = TOUCHY[next() % sizeof(TOUCHY)]; break;
        case 3:
            for (size_t k = at; k < at + 2 + next() % 3 && k < size; k++)
                p[k] = TOUCHY[next() % sizeof(TOUCHY)];
            break;
        case 4:  // Cut short.
            size = 4 + next() % (size - 4);
            break;
        case 5: {  // A piece taken out.
            size_t n = 1 + next() % 64;
            if (at + n < size) {
                memmove(p + at, p + at + n, size - at - n);
                size -= n;
            }
            break;
        }
        case 6: {  // A piece said twice.
            size_t n = 1 + next() % 64;
            if (at + n < size && size + n <= SEED_BYTES_MAX) {
                memmove(p + at + n, p + at, size - at);
                size += n;
            }
            break;
        }
        default: {  // A piece of another file.
            size_t n = 1 + next() % 256;
            if (other->size > n && at + n < size)
                memcpy(p + at, other->data + next() % (other->size - n), n);
            break;
        }
        }
    }
    return size;
}

static void tryExif(const uint8_t *data, size_t size)
{
    ExifInfo e;
    exifParse(data, size, &e);
    if (e.thumb_size && e.thumb_offset + e.thumb_size > size)
        abort();
}

static void tryProbe(const uint8_t *data, size_t size)
{
    ImgInfo info;
    if (imgProbe(data, size, &info) == IMG_OK && (info.w <= 0 || info.h <= 0))
        abort();
    if (info.exif_size) {
        if (info.exif_offset > size || info.exif_size > size - info.exif_offset)
            abort();
        tryExif(data + info.exif_offset, info.exif_size);
    }
}

static void tryDecode(const uint8_t *data, size_t size)
{
    tryProbe(data, size);
    ImgInfo info;
    if (imgProbe(data, size, &info) == IMG_OK && (uint64_t)info.w * (uint64_t)info.h > CASE_PIXELS_MAX)
        return;
    ImgRequest r = {.max_w = 1 + (int)(next() % 400), .max_h = 1 + (int)(next() % 400), .cover = next() % 3 == 0};
    if (next() % 3 == 0)
        r = (ImgRequest){.rx = (int)(next() % 400), .ry = (int)(next() % 300), .rw = 1 + (int)(next() % 400),
                         .rh = 1 + (int)(next() % 300), .denom = 1 << (next() % 4)};
    ImgPixels px;
    if (imgDecode(data, size, &r, &px) == IMG_OK) {
        volatile uint32_t sum = 0;  // Every pixel there to be read.
        for (int i = 0; i < px.w * px.h; i++)
            sum += px.px[i];
        imgPixelsFree(&px);
    }
}

static void tryIndex(const uint8_t *data, size_t size)
{
    if (size < 8)
        return;
    uint8_t *fixed = malloc(size);  // With its sum right, or nothing past it would be tried.
    memcpy(fixed, data, size);
    uint32_t sum = photoIndexSum(fixed, size - 4);
    for (int i = 0; i < 4; i++)
        fixed[size - 4 + (size_t)i] = (uint8_t)(sum >> (8 * i));
    data = fixed;
    PhotoIndex index = {0};
    if (photoIndexParse(&index, data, size))
        for (size_t i = 0; i < index.count; i++)
            if (strlen(index.items[i].path) >= PHOTO_PATH_MAX)
                abort();
    photoIndexFree(&index);
    free(fixed);
}

// A PNG's sums put right, in place: without it, libpng stops at the first change.
static void tryPng(const uint8_t *data, size_t size)
{
    uint8_t *fixed = malloc(size);
    memcpy(fixed, data, size);
    for (size_t at = 8; next() % 16 && size - at >= 12 && at < size;) {
        size_t n = (size_t)fixed[at] << 24 | (size_t)fixed[at + 1] << 16 | (size_t)fixed[at + 2] << 8 | fixed[at + 3];
        if (n > size - at - 12)
            break;
        uint32_t sum = (uint32_t)crc32(0, fixed + at + 4, (uInt)n + 4);
        for (int i = 0; i < 4; i++)
            fixed[at + 8 + n + (size_t)i] = (uint8_t)(sum >> (24 - 8 * i));
        at += 12 + n;
    }
    tryDecode(fixed, size);
    free(fixed);
}

typedef void (*Trier)(const uint8_t *data, size_t size);

static void run(const char *folder, const char *name, const char *const *ends, Trier trier, long n, uint64_t seed)
{
    static Seed seeds[SEEDS_MAX];
    int count = 0;
    loadSeeds(folder, ends, seeds, &count);
    loadSeeds("corpus", ends, seeds, &count);
    if (!count) {
        printf("%s: no seeds\n", name);
        exit(1);
    }
    g_slowest = 0;
    long slow = 0;
    double start = nowMs();
    const char *keep = getenv("KAIPHOTOS_FUZZ_KEEP");
    for (int i = 0; i < count; i++)
        trier(seeds[i].data, seeds[i].size);
    uint8_t *work = malloc(SEED_BYTES_MAX);
    for (long i = 0; i < n; i++) {
        g_random = (seed * 1000003u + (uint64_t)i) * 0x9E3779B97F4A7C15ull | 1;
        next(), next();
        const Seed *s = &seeds[next() % (unsigned)count];
        memcpy(work, s->data, s->size);
        size_t size = mutate(work, s->size, &seeds[next() % (unsigned)count]);
        uint8_t *exact = malloc(size);  // Its end is an end for ASan too.
        memcpy(exact, work, size);
        if (keep) {
            FILE *f = fopen("fuzz_last.bin", "wb");
            fwrite(exact, 1, size, f);
            fclose(f);
        }
        double t = nowMs();
        trier(exact, size);
        t = nowMs() - t;
        free(exact);
        if (t > SLOW_MS) {
            slow++;
            printf("%s: case %ld took %.0f ms\n", name, i, t);
        }
        g_slowest = t > g_slowest ? t : g_slowest;
        if (i % 100000 == 99999) {
            printf("%s: %ld\n", name, i + 1);
            fflush(stdout);
        }
    }
    free(work);
    printf("%s: %ld cases from %d seeds (seed %llu), %.0f s, slowest %.0f ms, %ld slow: OK\n", name, n, count,
           (unsigned long long)seed, (nowMs() - start) / 1e3, g_slowest, slow);
    fflush(stdout);
    for (int i = 0; i < count; i++)
        free(seeds[i].data);
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        const char *ends[4];
        Trier trier;
    } FORMATS[] = {
        {"exif", {".bin"}, tryExif},          {"probe", {".jpg", ".png", ".webp"}, tryProbe},
        {"jpeg", {".jpg"}, tryDecode},        {"png", {".png"}, tryPng},
        {"webp", {".webp"}, tryDecode},       {"gif", {".gif"}, tryDecode},
        {"index", {".idx"}, tryIndex},
    };
    if (argc < 4)
        return 2;
    uint64_t seed = argc > 4 ? strtoull(argv[4], NULL, 10) : 1;
    bool any = false;
    for (size_t i = 0; i < sizeof(FORMATS) / sizeof(FORMATS[0]); i++)
        if (strcmp(argv[2], "all") == 0 || strcmp(argv[2], FORMATS[i].name) == 0) {
            any = true;
            run(argv[1], FORMATS[i].name, FORMATS[i].ends, FORMATS[i].trier, atol(argv[3]), seed);
        }
    return any ? 0 : 2;
}
