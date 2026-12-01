// How long photos take to decode here, as the app asks for them: at the
// screen's size, as a thumbnail, and a part at full detail.
//   speed FILE...
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>

#include "img.h"

static uint8_t *readAll(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc(*size);
    if (data && fread(data, 1, *size, f) != *size)
        *size = 0;
    fclose(f);
    return data;
}

static void run(const char *what, const uint8_t *data, size_t size, const ImgRequest *r)
{
    ImgPixels px;
    uint64_t start = imgNowMs();
    ImgError error = imgDecode(data, size, r, &px);
    printf("  %-10s %4d ms  %s %dx%d\n", what, (int)(imgNowMs() - start), error ? "failed" : "", px.w, px.h);
    imgPixelsFree(&px);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        size_t size = 0;
        uint8_t *data = readAll(argv[i], &size);
        ImgInfo info;
        if (!data || imgProbe(data, size, &info) != IMG_OK) {
            printf("%s: not a picture\n", argv[i]);
            free(data);
            continue;
        }
        ImgRequest screen = {.max_w = 1920, .max_h = 1080}, thumb = {.max_w = 360, .max_h = 360, .cover = true};
        ImgRequest part = {.rx = info.w / 2, .ry = info.h / 2, .rw = 2400, .rh = 1350, .denom = 1};
        uint64_t peak = 0;
        imgCheckLimits(&info, &screen, &peak);
        printf("%s: %s %dx%d, %.1f MB, %d MB to decode\n", argv[i], imgTypeName(info.type), info.w, info.h,
               (double)size / 1048576, (int)(peak >> 20));
        run("screen", data, size, &screen);
        run("thumbnail", data, size, &thumb);
        run("part", data, size, &part);
        free(data);
    }
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    printf("peak memory %ld MB\n", usage.ru_maxrss / 1024);
    return 0;
}
