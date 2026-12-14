/*
 * memory.c - the box's block of memory, seen as a row of pages
 *
 * Linux keeps a "soft-dirty" mark for every page of a process and sets it
 * when the page is written. We ask the kernel to clear the marks, and later
 * read them back to learn which pages of the block were written since.
 */

#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#include <sands/memory.h>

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

/* memory_clear_dirty - from now on, no page counts as written */
void memory_clear_dirty(void)
{
	int file = open("/proc/self/clear_refs", O_WRONLY);

	/* writing "4" clears the soft-dirty mark of every page we have */
	if (file < 0 || write(file, "4", 1) != 1)
		abort();
	close(file);
}

/*
 * Reads the kernel's records for all the pages of the block into @entries.
 * The file holds one 64-bit entry for every page of our address space, in
 * address order, so the block's entries sit next to each other.
 */
static void read_page_entries(uint64_t *entries)
{
	int pagemap_file = open("/proc/self/pagemap", O_RDONLY);
	uintptr_t first_page_address = (uintptr_t)block;
	off_t first_entry_offset =
		first_page_address / MEMORY_PAGE_SIZE * sizeof(uint64_t);
	ssize_t entries_size = page_count * sizeof(uint64_t);

	if (pagemap_file < 0)
		abort();
	if (pread(pagemap_file, entries, entries_size, first_entry_offset)
	    != entries_size)
		abort();
	close(pagemap_file);
}

/* memory_list_dirty_pages - finds the pages written since the last clear */
size_t memory_list_dirty_pages(size_t *page_numbers)
{
	uint64_t *entries = malloc(page_count * sizeof(uint64_t));
	uint64_t soft_dirty_mark = 1ULL << 55;
	size_t dirty_count = 0;
	size_t page_number;

	read_page_entries(entries);
	for (page_number = 0; page_number < page_count; page_number++) {
		if ((entries[page_number] & soft_dirty_mark) == 0)
			continue;
		page_numbers[dirty_count] = page_number;
		dirty_count = dirty_count + 1;
	}
	free(entries);
	return dirty_count;
}
