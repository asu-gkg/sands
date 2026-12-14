/*
 * memory.h - the box's block of memory, seen as a row of pages
 *
 * The block remembers which of its pages have been written. A snapshot uses
 * this to save only the pages that changed since the previous snapshot.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#define MEMORY_PAGE_SIZE	4096

/* makes the block: at least @size bytes, all zeroes; returns its start */
void *memory_create(size_t size);
/* how many pages the block has */
size_t memory_page_count(void);
/* where page @page_number starts; pages are numbered from 0 */
void *memory_page(size_t page_number);

/* forgets every write so far: from now on, no page counts as written */
void memory_clear_dirty(void);
/*
 * Finds the pages written since the last memory_clear_dirty().
 * Stores their numbers in @page_numbers, which needs room for
 * memory_page_count() entries, and returns how many there are.
 */
size_t memory_list_dirty_pages(size_t *page_numbers);
