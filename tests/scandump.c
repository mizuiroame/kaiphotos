// Lists what the scanner finds in a folder: for checking the photos made for the console.
//   scandump FOLDER
#include <stdio.h>

#include "datetext.h"
#include "photoscan.h"

int main(int argc, char **argv)
{
    PhotoIndex none = {0}, index;
    volatile bool cancel = false;
    volatile size_t found;
    if (argc < 2 || !photoScanRun(argv[1], NULL, &none, &index, &cancel, &found))
        return 1;
    for (size_t i = 0; i < index.count; i++) {
        const Photo *p = &index.items[i];
        char day[64];
        dateDay(day, sizeof(day), p->taken);
        printf("%-60s %5dx%-5d turn %d %s error %d date %d %s\n", p->path, p->w, p->h, p->orientation,
               imgTypeName((ImgType)p->type), p->error, p->date_source, day);
    }
    printf("%d photos\n", (int)index.count);
    photoIndexFree(&index);
    return 0;
}
