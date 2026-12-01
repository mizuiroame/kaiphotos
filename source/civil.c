#include "civil.h"

#include <ctype.h>
#include <string.h>

#define DAY 86400

static bool leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

bool civilValid(const Civil *c)
{
    static const int DAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (c->year < 1900 || c->year > 2199 || c->month < 1 || c->month > 12)
        return false;
    int days = DAYS[c->month - 1] + (c->month == 2 && leap(c->year) ? 1 : 0);
    return c->day >= 1 && c->day <= days && c->hour >= 0 && c->hour < 24 && c->minute >= 0 && c->minute < 60 &&
           c->second >= 0 && c->second <= 60;
}

// Days since 1970 and back, in the proleptic Gregorian calendar (eras of 400 years, years from March).
int64_t civilSeconds(const Civil *c)
{
    int64_t y = c->year - (c->month <= 2), era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400, doy = (153 * (c->month + (c->month > 2 ? -3 : 9)) + 2) / 5 + c->day - 1;
    int64_t days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return days * DAY + c->hour * 3600 + c->minute * 60 + c->second;
}

Civil civilFrom(int64_t seconds)
{
    int64_t days = seconds / DAY, rest = seconds % DAY;
    if (rest < 0) {
        rest += DAY;
        days--;
    }
    int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    Civil c;
    c.day = (int)(doy - (153 * mp + 2) / 5 + 1);
    c.month = (int)(mp < 10 ? mp + 3 : mp - 9);
    c.year = (int)(yoe + era * 400 + (c.month <= 2));
    c.hour = (int)(rest / 3600), c.minute = (int)(rest / 60 % 60), c.second = (int)(rest % 60);
    return c;
}

// n digits at p as a number; -1 if they aren't all there.
static int digits(const char *p, int n)
{
    int v = 0;
    for (int i = 0; i < n; i++) {
        if (!isdigit((unsigned char)p[i]))
            return -1;
        v = v * 10 + (p[i] - '0');
    }
    return v;
}

// The time of day after a date: one separator, then six digits with or without separators.
static void timeAfter(const char *p, Civil *c)
{
    if (!*p || isdigit((unsigned char)*p))
        return;
    p++;
    int hour = digits(p, 2);
    if (hour < 0)
        return;
    const char *q = p + 2;
    if (*q == '.' || *q == '-' || *q == '_' || *q == ':')
        q++;
    int minute = digits(q, 2);
    if (minute < 0)
        return;
    q += 2;
    if (*q == '.' || *q == '-' || *q == '_' || *q == ':')
        q++;
    int second = digits(q, 2);
    if (second < 0 || hour > 23 || minute > 59 || second > 59)
        return;
    c->hour = hour, c->minute = minute, c->second = second;
}

bool civilFromName(const char *name, int64_t *seconds)
{
    for (const char *p = name; *p; p++) {
        if (!isdigit((unsigned char)*p) || (p > name && isdigit((unsigned char)p[-1])))
            continue;  // A date starts where a number does.
        Civil c = {0};
        const char *after = NULL;
        if (digits(p, 8) >= 0 && !isdigit((unsigned char)p[8])) {
            c = (Civil){digits(p, 4), digits(p + 4, 2), digits(p + 6, 2), 0, 0, 0};
            after = p + 8;
        } else if (digits(p, 4) >= 0 && (p[4] == '-' || p[4] == '_' || p[4] == '.') && digits(p + 5, 2) >= 0 &&
                   p[7] == p[4] && digits(p + 8, 2) >= 0 && !isdigit((unsigned char)p[10])) {
            c = (Civil){digits(p, 4), digits(p + 5, 2), digits(p + 8, 2), 0, 0, 0};
            after = p + 10;
        }
        if (!after || c.year < 1990 || c.year > 2100 || !civilValid(&c))
            continue;
        timeAfter(after, &c);
        *seconds = civilSeconds(&c);
        return true;
    }
    return false;
}
