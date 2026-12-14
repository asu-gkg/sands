/*
 * memory.c - the box's block of memory, seen as a row of pages
 *
 * This file makes the block. Which of its pages were written is found out
 * in dirty.c.
 */

#define _GNU_SOURCE
#include <stdlib.h>
#include <sys/mman.h>

#include <sands/memory.h>

#include "dirty.h"

static char *block;
static size_t page_count;

/* memory_create - makes the block: at least @size bytes, all zeroes */
void *memory_create(size_t size)
{
	size_t block_size;
	char *region;

	page_count = size / MEMORY_PAGE_SIZE;
	if (size % MEMORY_PAGE_SIZE != 0)
		page_count = page_count + 1;
	block_size = page_count * MEMORY_PAGE_SIZE;

	if (block_size > MEMORY_REGION_SIZE)
		abort();

	/* claim the whole region, so that nothing else can ever land in it */
	region = mmap((void *)MEMORY_ADDRESS, MEMORY_REGION_SIZE, PROT_NONE,
		      MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE |
		      MAP_FIXED_NOREPLACE, -1, 0);
	if (region != (void *)MEMORY_ADDRESS)
		abort();

	/* the block is its first part; programs loaded into it must run */
	block = region;
	if (mprotect(block, block_size, PROT_READ | PROT_WRITE | PROT_EXEC))
		abort();

	/*
	 * Linux may back memory with "huge" pages of 2 MB. One write would
	 * then mark 512 of our pages as written, so we ask it not to.
	 */
	if (madvise(block, block_size, MADV_NOHUGEPAGE) != 0)
		abort();

	/* a new block has not been written yet */
	dirty_start();
	memory_clear_dirty();
	return block;
}

/* memory_page_count - how many pages the block has */
size_t memory_page_count(void)
{
	return page_count;
}

/* memory_page - where page @page_number starts */
void *memory_page(size_t page_number)
{
	return block + page_number * MEMORY_PAGE_SIZE;
}
