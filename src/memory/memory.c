/*
 * memory.c - the box's block of memory, seen as a row of pages
 */

#include <stdlib.h>
#include <sys/mman.h>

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
