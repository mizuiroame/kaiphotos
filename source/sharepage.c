// Share on the local network's page (sharepage.h).
#include "sharepage.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "httpserve.h"
#include "lang.h"

#define PAGE_TOP_MAX 8192
#define ITEM_MAX 400     // An item's markup, without its name.
#define ESCAPED_RATIO 6  // "&quot;" for '"': an escaped name is at most this many times longer.

typedef struct {
    char *at;
    size_t used, size;
    bool full;
} Page;

// A language's id, as in settings.txt: 1 to 15 letters and '-'.
static bool langIdValid(const char *lang)
{
    size_t n = strlen(lang);
    if (n == 0 || n > 15)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!((lang[i] >= 'a' && lang[i] <= 'z') || (lang[i] >= 'A' && lang[i] <= 'Z') || lang[i] == '-'))
            return false;
    return true;
}

static void add(Page *p, const char *format, ...)
{
    if (p->full)
        return;
    va_list args;
    va_start(args, format);
    int n = vsnprintf(p->at + p->used, p->size - p->used, format, args);
    va_end(args);
    if (n < 0 || (size_t)n >= p->size - p->used)
        p->full = true;
    else
        p->used += (size_t)n;
}

static void addEscaped(Page *p, const char *text)
{
    if (!p->full && !httpEscape(text, p->at, p->size, &p->used))
        p->full = true;
}

// The heading: "%d photos" with the number apart, to be drawn in the accent color.
static void heading(Page *p, size_t count)
{
    const char *format = T("%d photos");
    const char *mark = strstr(format, "%d");
    char number[24], before[128] = "";
    snprintf(number, sizeof(number), "%zu", count);
    if (!mark) {
        add(p, "<h1><em>%s</em></h1>", number);
        return;
    }
    snprintf(before, sizeof(before), "%.*s", (int)(mark - format), format);
    add(p, "<h1>");
    addEscaped(p, before);
    add(p, "<em>%s</em>", number);
    addEscaped(p, mark + 2);
    add(p, "</h1>");
}

static void top(Page *p, size_t count, const char *lang)
{
    add(p, "<!DOCTYPE html>\n<html lang=\"%s\"><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1, viewport-fit=cover\">"
           "<meta name=\"color-scheme\" content=\"dark light\"><meta name=\"robots\" content=\"noindex\">"
           "<title>KaiPhotos</title><link rel=\"icon\" href=\"/icon.png\"><link rel=\"stylesheet\" href=\"/app.css\">"
           "<script src=\"/app.js\" defer></script></head><body>\n",
        lang);
    add(p, "<header class=\"top\"><a class=\"brand\" href=\"/\"><img src=\"/icon.png\" alt=\"\" width=\"44\" "
           "height=\"44\"><span class=\"words\"><span class=\"name\">KaiPhotos</span><span class=\"tag\">");
    addEscaped(p, T("Sharing on the local network"));
    add(p, "</span></span></a><div class=\"tools\"><button id=\"all\" class=\"pill\" type=\"button\" hidden>"
           "<span class=\"icon-dl\"></span><span class=\"label\">");
    addEscaped(p, T("Download all"));
    add(p, "</span><span class=\"n\">%zu</span></button><button id=\"theme\" class=\"round\" type=\"button\" "
           "aria-label=\"", count);
    addEscaped(p, T("Light or dark"));
    add(p, "\" hidden></button></div></header>\n<main><section class=\"intro\">");
    heading(p, count);
    add(p, "<p>");
    addEscaped(p, T("Only to look at and download: nothing can be sent to the console."));
    add(p, "</p></section>\n<ul class=\"grid\">\n");
}

static void item(Page *p, size_t n, const char *name)
{
    add(p, "<li><a class=\"shot\" href=\"/p/%zu\"><img src=\"/t/%zu\" alt=\"", n, n);
    addEscaped(p, name);
    add(p, "\" loading=\"lazy\" decoding=\"async\"></a><a class=\"dl\" href=\"/d/%zu\" download title=\"", n);
    addEscaped(p, T("Download"));
    add(p, "\" aria-label=\"");
    addEscaped(p, T("Download"));
    add(p, ": ");
    addEscaped(p, name);
    add(p, "\"></a></li>\n");
}

// The footer, and the lightbox the script fills.
static void bottom(Page *p)
{
    add(p, "</ul></main>\n<footer class=\"foot\"><img src=\"/seal.png\" alt=\"\" width=\"18\" height=\"30\">"
           "<span class=\"mark\">MIZUIRO</span><span>KaiPhotos &middot; MIT</span></footer>\n");
    add(p, "<div id=\"box\" class=\"box\" role=\"dialog\" aria-modal=\"true\" hidden><div class=\"bar\">"
           "<span class=\"what\"><span id=\"box-title\" class=\"title\"></span><span id=\"box-at\" class=\"at\">"
           "</span></span><a id=\"box-save\" class=\"pill\" href=\"/\" download><span class=\"icon-dl\"></span>"
           "<span class=\"label\">");
    addEscaped(p, T("Download"));
    add(p, "</span></a><button id=\"box-close\" class=\"round x\" type=\"button\" aria-label=\"");
    addEscaped(p, T("Close"));
    add(p, "\"></button></div><div class=\"stage\"><img id=\"box-img\" alt=\"\">"
           "<button id=\"box-prev\" class=\"round nav prev\" type=\"button\" aria-label=\"");
    addEscaped(p, T("Previous"));
    add(p, "\"></button><button id=\"box-next\" class=\"round nav next\" type=\"button\" aria-label=\"");
    addEscaped(p, T("Next"));
    add(p, "\"></button></div></div>\n</body></html>\n");
}

char *sharePageBuild(const char *const *names, size_t count, const char *lang, size_t *size)
{
    Page p = {.size = PAGE_TOP_MAX};
    if (!langIdValid(lang))
        lang = "en";
    for (size_t i = 0; i < count; i++) {
        size_t grow = ITEM_MAX + 2 * ESCAPED_RATIO * strlen(names[i]);
        if (p.size > (size_t)-1 - grow)
            return NULL;
        p.size += grow;
    }
    if (!(p.at = malloc(p.size)))
        return NULL;
    p.at[0] = '\0';
    top(&p, count, lang);
    for (size_t i = 0; i < count; i++)
        item(&p, i, names[i]);
    bottom(&p);
    if (p.full) {  // Not expected: the sizes above are the most it takes.
        free(p.at);
        return NULL;
    }
    *size = p.used;
    return p.at;
}
