/*
 * memory.h - the box's block of memory, seen as a row of pages
 *
 * The block remembers which of its pages have been written. A snapshot uses
 * this to save only the pages that changed since the previous snapshot.
 *
 * The block always starts at the same address, MEMORY_ADDRESS, inside a
 * region that nothing else may use. So a program in the box can be told
 * apart from our own code by its address alone, and a snapshot can be put
 * back in any process, since the addresses inside it stay valid.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#define MEMORY_PAGE_SIZE	4096

/* where the block starts, and how much address space is kept for it */
#define MEMORY_ADDRESS		0x700000000000UL
#define MEMORY_REGION_SIZE	(1UL << 34)	/* 16 GB */

/* makes the block: at least @size bytes, all zeroes; returns MEMORY_ADDRESS */
void *memory_create(size_t size);
/* how many pages the block has */
size_t memory_page_count(void);
/* where page @page_number starts; pages are numbered from 0 */
void *memory_page(size_t page_number);

/*
 * A copy of this process made with fork() must go on knowing which pages
 * were written. Call the first of these just before fork(), and the
 * second in the new process as the first thing it does.
 */
void memory_prepare_copy(void);
void memory_continue_in_copy(void);

/* forgets every write so far: from now on, no page counts as written */
void memory_clear_dirty(void);
/*
 * The same, and quicker, for a caller that has just listed the dirty pages
 * and has not let anything write to the block since.
 */
void memory_clear_listed(void);
/*
 * The same for a caller that has listed the dirty pages and has since
 * written to the @count pages in @page_numbers, and to no others.
 */
void memory_clear_written(const size_t *page_numbers, size_t count);
/*
 * Finds the pages written since the last memory_clear_dirty().
 * Stores their numbers in @page_numbers, which needs room for
 * memory_page_count() entries, and returns how many there are.
 */
size_t memory_list_dirty_pages(size_t *page_numbers);
