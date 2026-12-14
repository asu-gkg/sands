/*
 * memory.c - the box's block of memory, seen as a row of pages
 *
 * Linux keeps a "soft-dirty" mark for every page of a process and sets it
 * when the page is written. We ask the kernel to clear the marks, and later
 * read them back to learn which pages of the block were written since.
 */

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
	char *mapping;

	page_count = size / MEMORY_PAGE_SIZE;
	if (size % MEMORY_PAGE_SIZE != 0)
		page_count = page_count + 1;
	block_size = page_count * MEMORY_PAGE_SIZE;

	/*
	 * Reserve one extra page before the block and one after it, and
	 * leave both unusable. They keep the kernel from joining the block
	 * with a neighbouring mapping, which would confuse dirty tracking.
	 */
	mapping = mmap(NULL, block_size + 2 * MEMORY_PAGE_SIZE, PROT_NONE,
		       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (mapping == MAP_FAILED)
		abort();
	block = mapping + MEMORY_PAGE_SIZE;
	if (mprotect(block, block_size, PROT_READ | PROT_WRITE) != 0)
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

/* returns true if the kernel's record for a page has the soft-dirty mark */
static bool page_is_dirty(int pagemap_file, size_t page_number)
{
	/* the file holds one 64-bit entry per page of our address space */
	uint64_t entry;
	uintptr_t page_address = (uintptr_t)memory_page(page_number);
	off_t entry_offset = page_address / MEMORY_PAGE_SIZE * sizeof(entry);
	uint64_t soft_dirty_mark = 1ULL << 55;

	if (pread(pagemap_file, &entry, sizeof(entry), entry_offset)
	    != sizeof(entry))
		abort();
	return (entry & soft_dirty_mark) != 0;
}

/* memory_list_dirty_pages - finds the pages written since the last clear */
size_t memory_list_dirty_pages(size_t *page_numbers)
{
	int pagemap_file = open("/proc/self/pagemap", O_RDONLY);
	size_t dirty_count = 0;
	size_t page_number;

	if (pagemap_file < 0)
		abort();
	for (page_number = 0; page_number < page_count; page_number++) {
		if (!page_is_dirty(pagemap_file, page_number))
			continue;
		page_numbers[dirty_count] = page_number;
		dirty_count = dirty_count + 1;
	}
	close(pagemap_file);
	return dirty_count;
}
