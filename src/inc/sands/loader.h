/*
 * loader.h - puts an executable file from disk into memory
 *
 * An executable file says which of its parts must be in memory to run it
 * (its "segments": the code, the data), where each goes relative to the
 * others, and at which instruction the program starts.
 */

#pragma once

#include <stddef.h>

/*
 * Loads the executable at @path into the @room bytes at @where, which must
 * be all zeroes. Returns the address of the program's first instruction,
 * or NULL if the file is missing, is not a program we can load, or does not
 * fit.
 *
 * Only programs that can be placed at any address are accepted.
 */
void *loader_load(const char *path, void *where, size_t room);
