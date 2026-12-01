#include "datetext.h"

#include <stdio.h>
#include <string.h>

#include "civil.h"
#include "lang.h"
#include "photoindex.h"

static const char *const MONTHS[12] = {N_("January"), N_("February"), N_("March"),     N_("April"),
                                       N_("May"),     N_("June"),     N_("July"),      N_("August"),
                                       N_("September"), N_("October"), N_("November"), N_("December")};
static const char *const SHORT[12] = {N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May."), N_("Jun"),
                                      N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"),  N_("Dec")};

void dateFill(char *out, size_t size, const char *shape, const char *month, int m, int day, int year)
{
    char numbers[3][16];
    snprintf(numbers[0], sizeof(numbers[0]), "%d", m);
    snprintf(numbers[1], sizeof(numbers[1]), "%d", day);
    snprintf(numbers[2], sizeof(numbers[2]), "%d", year);
    const struct {
        const char *name, *value;
    } parts[] = {{"{month}", month}, {"{m}", numbers[0]}, {"{day}", numbers[1]}, {"{year}", numbers[2]}};
    size_t n = 0;
    while (*shape && n + 1 < size) {
        const char *value = NULL;
        for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]) && !value; i++) {
            size_t length = strlen(parts[i].name);
            if (strncmp(shape, parts[i].name, length) == 0) {
                value = parts[i].value;
                shape += length;
            }
        }
        if (!value) {
            out[n++] = *shape++;
            continue;
        }
        while (*value && n + 1 < size)
            out[n++] = *value++;
    }
    out[n] = '\0';
}

static void fill(char *out, size_t size, int64_t taken, const char *shape, const char *const *names)
{
    if (taken == PHOTO_NO_DATE) {
        snprintf(out, size, "%s", T("No date"));
        return;
    }
    Civil c = civilFrom(taken);
    dateFill(out, size, shape, T(names[c.month - 1]), c.month, c.day, c.year);
}

void dateMonth(char *out, size_t size, int64_t taken)
{
    fill(out, size, taken, T("{month} {year}"), MONTHS);
}

void dateDay(char *out, size_t size, int64_t taken)
{
    fill(out, size, taken, T("{month} {day}, {year}"), MONTHS);
}

void dateShort(char *out, size_t size, int64_t taken)
{
    fill(out, size, taken, T("{month}  {year}"), SHORT);
}
