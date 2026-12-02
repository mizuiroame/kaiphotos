// Photos in order and in groups, albums and folders, and dates as text.
#include <stdio.h>
#include <string.h>

#include "album.h"
#include "check.h"
#include "civil.h"
#include "datetext.h"
#include "lang.h"
#include "timeline.h"

static int64_t at(int y, int mo, int d, int h)
{
    Civil c = {y, mo, d, h, 0, 0};
    return civilSeconds(&c);
}

static void add(PhotoIndex *index, const char *path, int64_t taken)
{
    Photo p = {.path = (char *)path, .taken = taken, .orientation = 1};
    CHECK(photoIndexAdd(index, &p));
}

static PhotoIndex sample(void)
{
    PhotoIndex index = {0};
    add(&index, "s/b/one.jpg", at(2024, 3, 10, 8));
    add(&index, "s/a/two.jpg", at(2024, 3, 10, 20));
    add(&index, "s/a/three.jpg", at(2024, 3, 31, 23));
    add(&index, "s/a/four.jpg", at(2024, 4, 1, 0));
    add(&index, "s/a/deep/five.jpg", at(2023, 12, 31, 23));
    add(&index, "s/a/deep/er/six.jpg", at(1969, 7, 20, 20));
    add(&index, "s/none.jpg", PHOTO_NO_DATE);
    add(&index, "s/b/Ten.jpg", at(2024, 3, 10, 8));
    photoIndexSort(&index);
    return index;
}

static bool is(const PhotoIndex *index, const PhotoList *list, size_t place, const char *name)
{
    return place < list->count && strcmp(photoName(index->items[list->photos[place]].path), name) == 0;
}

static bool inDeep(const Photo *p, const void *arg)
{
    (void)arg;
    return strstr(p->path, "/deep/") != NULL;
}

static void testLists(void)
{
    PhotoIndex index = sample();
    PhotoList list;
    CHECK(photoListBuild(&list, &index, ORDER_NEWEST, GROUP_MONTH, NULL, NULL) && list.count == 8);
    static const char *const NEWEST[] = {"four.jpg", "three.jpg", "two.jpg", "Ten.jpg", "one.jpg", "five.jpg", "six.jpg", "none.jpg"};
    for (size_t i = 0; i < 8; i++)
        CHECK(is(&index, &list, i, NEWEST[i]));
    CHECK(list.section_count == 5 && list.sections[1].first == 1 && list.sections[1].count == 4);
    CHECK(list.sections[4].date == PHOTO_NO_DATE && photoListSection(&list, 3) == 1 && photoListSection(&list, 7) == 4 &&
          photoListSection(&list, 0) == 0);
    // Month by month, down and up.
    CHECK(photoListMonth(&list, &index, 0, 1) == 1 && photoListMonth(&list, &index, 2, 1) == 5 &&
          photoListMonth(&list, &index, 7, 1) == 7);
    CHECK(photoListMonth(&list, &index, 3, -1) == 1 && photoListMonth(&list, &index, 1, -1) == 0 &&
          photoListMonth(&list, &index, 0, -1) == 0 && photoListMonth(&list, &index, 5, -1) == 1);
    CHECK(photoListMonth(&list, &index, 99, 1) == 7);
    CHECK(photoListFind(&list, list.photos[6]) == 6 && photoListFind(&list, 99) == -1);
    photoListFree(&list);
    CHECK(photoListBuild(&list, &index, ORDER_OLDEST, GROUP_DAY, NULL, NULL));
    CHECK(is(&index, &list, 0, "six.jpg") && is(&index, &list, 7, "none.jpg") && list.section_count == 6);
    photoListFree(&list);
    CHECK(photoListBuild(&list, &index, ORDER_NAME, GROUP_MONTH, NULL, NULL));
    CHECK(is(&index, &list, 0, "five.jpg") && is(&index, &list, 5, "Ten.jpg") && list.section_count == 1);
    photoListFree(&list);
    CHECK(photoListBuild(&list, &index, ORDER_NEWEST, GROUP_NONE, inDeep, NULL) && list.count == 2 && list.section_count == 1);
    photoListFree(&list);
    PhotoIndex empty = {0};
    CHECK(photoListBuild(&list, &empty, ORDER_NEWEST, GROUP_DAY, NULL, NULL) && !list.count);
    CHECK(photoListMonth(&list, &empty, 0, 1) == 0);
    photoListFree(&list);
    photoIndexFree(&index);
    CHECK(photoMonth(PHOTO_NO_DATE) == INT32_MIN && photoMonth(at(1969, 12, 31, 5)) == 1969 * 12 + 11);
}

static void testAlbums(void)
{
    PhotoIndex index = sample();
    AlbumList list;
    CHECK(albumListBuild(&list, &index, true) && list.count == 5);  // No captures: no album of them.
    CHECK(strcmp(list.items[0].path, "s/a") == 0 && strcmp(list.items[0].name, "a") == 0 && list.items[0].count == 3);
    CHECK(strcmp(photoName(index.items[list.items[0].cover].path), "four.jpg") == 0);
    CHECK(list.items[4].newest == PHOTO_NO_DATE);
    albumListFree(&list);
    CHECK(albumListInside(&list, &index, "s/") && list.count == 2 && strcmp(list.items[0].name, "a") == 0 &&
          list.items[0].count == 5);
    albumListFree(&list);
    CHECK(albumListInside(&list, &index, "s/a") && list.count == 1 && strcmp(list.items[0].path, "s/a/deep") == 0);
    albumListFree(&list);
    CHECK(albumListInside(&list, &index, "s/b") && list.count == 0);
    albumListFree(&list);
    PhotoList photos;
    CHECK(photoListBuild(&photos, &index, ORDER_NEWEST, GROUP_NONE, albumHas, "s/a") && photos.count == 3);
    photoListFree(&photos);
    photoIndexFree(&index);
    char folder[64] = "sdmc:/photos/x/y";
    CHECK(folderInside(folder, "sdmc:/photos") && !folderInside("sdmc:/photosX", "sdmc:/photos") &&
          folderInside("sdmc:/a", "sdmc:/"));
    CHECK(folderUp(folder, "sdmc:/photos") && strcmp(folder, "sdmc:/photos/x") == 0);
    CHECK(folderUp(folder, "sdmc:/photos") && !folderUp(folder, "sdmc:/photos") && strcmp(folder, "sdmc:/photos") == 0);
    char other[64] = "sdmc:/videos";
    CHECK(!folderUp(other, "sdmc:/photos"));
}

static void testText(void)
{
    char out[64];
    dateMonth(out, sizeof(out), at(2024, 2, 29, 3));
    CHECK(strcmp(out, "February 2024") == 0);
    dateDay(out, sizeof(out), at(2024, 2, 29, 3));
    CHECK(strcmp(out, "February 29, 2024") == 0);
    dateShort(out, sizeof(out), PHOTO_NO_DATE);
    CHECK(strcmp(out, "No date") == 0);
    dateFill(out, sizeof(out), "{year}-{m}-{day} {month} {x} {", "Mar", 3, 7, 2021);
    CHECK(strcmp(out, "2021-3-7 Mar {x} {") == 0);
    char small[6];
    dateFill(small, sizeof(small), "{month}{month}", "March", 3, 7, 2021);
    CHECK(strcmp(small, "March") == 0);
}

void testTimeline(void)
{
    testLists();
    testAlbums();
    testText();
}
