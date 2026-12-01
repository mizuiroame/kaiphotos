// The tests with threads, for ThreadSanitizer (make -C tests tsan).
#include <stdio.h>
#include <stdlib.h>

#include "check.h"
#include "fixtures.h"

int g_failures;
int g_checks;

void testIndex(void);
void testScan(void);
void testLoad(void);

const char *fixtureFolder(void)
{
    return "build/fixtures";
}

uint8_t *fixtureRead(const char *name, size_t *size)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", fixtureFolder(), name);
    FILE *f = fopen(path, "rb");
    if (!f)
        exit(1);
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc(*size + 1);
    if (!data || fread(data, 1, *size, f) != *size)
        exit(1);
    fclose(f);
    return data;
}

int main(void)
{
    testIndex();
    testScan();
    testLoad();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
