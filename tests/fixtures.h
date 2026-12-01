// The test pictures (make_fixtures.py), by name. Free what it gives.
#pragma once

#include <stddef.h>
#include <stdint.h>

uint8_t *fixtureRead(const char *name, size_t *size);
// Where they are.
const char *fixtureFolder(void);
