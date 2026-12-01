// Dates as the language writes them. The translations are templates with
// {month} (its name), {m} (its number), {day} and {year}, in any order.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// "January 2024", "January 31, 2024"; "No date" for PHOTO_NO_DATE.
void dateMonth(char *out, size_t size, int64_t taken);
void dateDay(char *out, size_t size, int64_t taken);
// "Jan 2024", short enough for the date bar.
void dateShort(char *out, size_t size, int64_t taken);
// Fills a template, for tests.
void dateFill(char *out, size_t size, const char *shape, const char *month, int m, int day, int year);
