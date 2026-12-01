// Dates without a time zone: the wall clock where a photo was taken, in
// seconds since 1970-01-01 00:00 of that clock.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int year, month, day;  // Month and day from 1.
    int hour, minute, second;
} Civil;

// False if it isn't a date there can be (a month 13, a 31 of June), or not of 1900 to 2199.
bool civilValid(const Civil *c);
int64_t civilSeconds(const Civil *c);
Civil civilFrom(int64_t seconds);
// The date in a file's name, as cameras and phones write it ("IMG_20240131_153000.jpg",
// "2024-01-31 15.30.00.jpg", "IMG-20240131-WA0001.jpg"). False if there's none.
bool civilFromName(const char *name, int64_t *seconds);
