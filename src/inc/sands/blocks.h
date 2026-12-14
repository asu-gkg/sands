/*
 * blocks.h - equal-sized blocks of the box's memory, handed out and returned
 *
 * The file system keeps the contents of files in these blocks. A block is
 * known by its number. The bookkeeping is kept in the box's memory, next to
 * the blocks, so it is committed and checked out with them.
 */

#pragma once

#include <stddef.h>

#define BLOCK_SIZE	4096

/* sets up the blocks in the @size bytes at @area, which must be all zeroes */
void blocks_init(void *area, size_t size);
/* returns the number of a block full of zeroes, or -1 if none is left */
int block_alloc(void);
/* gives block @block_number back */
void block_free(int block_number);
/* where block @block_number is in memory */
void *block_address(int block_number);
