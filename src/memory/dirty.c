/*
 * dirty.c - which pages of the block were written
 *
 * Linux can write-protect pages for us without stopping the writer (its
 * "userfaultfd", in asynchronous mode): the first write to a protected
 * page goes through, and the kernel notes that the page was written. One
 * request then gives us the written pages and protects them again.
 *
 * The kernel looks only at pages that exist. So the cost follows how much
 * memory is in use and how much of it was written, not how big the block
 * is. Needs Linux 6.7 or newer.
 */

#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/userfaultfd.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <sands/memory.h>

#include "dirty.h"

/* how many stretches of written pages the kernel reports in one answer */
#define STRETCHES_PER_ANSWER	1024
/* up to this many pages are worth a request each: see memory_clear_written() */
#define FEW_PAGES		64

static int protector = -1;	/* the userfaultfd that protects the block */
static int pagemap_file = -1;	/* where the kernel is asked what was written */

/* the pages found written since the last memory_clear_dirty() */
static size_t *written_pages;
static size_t written_count;

static uintptr_t block_start(void)
{
	return (uintptr_t)memory_page(0);
}

static uintptr_t block_end(void)
{
	return block_start() + memory_page_count() * MEMORY_PAGE_SIZE;
}

/* dirty_start - has the kernel protect the block's pages from now on */
void dirty_start(void)
{
	struct uffdio_api wanted = {
		.api = UFFD_API,
		.features = UFFD_FEATURE_WP_ASYNC,
	};
	struct uffdio_register whole_block = {
		.range = { block_start(), block_end() - block_start() },
		.mode = UFFDIO_REGISTER_MODE_WP,
	};

	protector = syscall(SYS_userfaultfd, O_CLOEXEC | UFFD_USER_MODE_ONLY);
	if (protector < 0 || ioctl(protector, UFFDIO_API, &wanted) < 0 ||
	    ioctl(protector, UFFDIO_REGISTER, &whole_block) < 0)
		abort();
	pagemap_file = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
	if (pagemap_file < 0)
		abort();
	if (written_pages == NULL)
		written_pages = malloc(memory_page_count() * sizeof(size_t));
}

/* appends the numbers of the pages from address @start up to @end */
static void add_written(uint64_t start, uint64_t end)
{
	uint64_t address;

	for (address = start; address < end; address += MEMORY_PAGE_SIZE) {
		written_pages[written_count] =
			(address - block_start()) / MEMORY_PAGE_SIZE;
		written_count = written_count + 1;
	}
}

/*
 * Asks the kernel which pages from address @start up to @end were written
 * since it was last asked, adds them to @written_pages, and has them
 * protected again. A page that does not exist yet is not protected: it
 * shows up as written once it exists.
 */
static void collect_written_in(uintptr_t start, uintptr_t end)
{
	static struct page_region stretches[STRETCHES_PER_ANSWER];
	struct pm_scan_arg request = {
		.size = sizeof(request),
		.flags = PM_SCAN_WP_MATCHING | PM_SCAN_CHECK_WPASYNC,
		.start = start,
		.end = end,
		.vec = (uintptr_t)stretches,
		.vec_len = STRETCHES_PER_ANSWER,
		.category_mask = PAGE_IS_WRITTEN,
		.category_anyof_mask = PAGE_IS_PRESENT | PAGE_IS_SWAPPED,
		.return_mask = PAGE_IS_WRITTEN,
	};
	long stretch_count;
	long i;

	/* one answer holds a limited number of stretches: ask until done */
	while (request.start < request.end) {
		stretch_count = ioctl(pagemap_file, PAGEMAP_SCAN, &request);
		if (stretch_count < 0)
			abort();
		for (i = 0; i < stretch_count; i++)
			add_written(stretches[i].start, stretches[i].end);
		request.start = request.walk_end;
	}
}

static void collect_written(void)
{
	collect_written_in(block_start(), block_end());
}

static int compare_page_numbers(const void *first, const void *second)
{
	size_t first_number = *(const size_t *)first;
	size_t second_number = *(const size_t *)second;

	if (first_number < second_number)
		return -1;
	return first_number > second_number;
}

/* puts @written_pages in order and drops numbers that are there twice */
static void tidy_written(void)
{
	size_t kept_count = 0;
	size_t i;

	qsort(written_pages, written_count, sizeof(size_t),
	      compare_page_numbers);
	for (i = 0; i < written_count; i++) {
		if (i > 0 && written_pages[i] == written_pages[i - 1])
			continue;
		written_pages[kept_count] = written_pages[i];
		kept_count = kept_count + 1;
	}
	written_count = kept_count;
}

/* memory_list_dirty_pages - finds the pages written since the last clear */
size_t memory_list_dirty_pages(size_t *page_numbers)
{
	bool had_some = written_count > 0;

	collect_written();
	/* a page listed before and written again is now there twice */
	if (had_some)
		tidy_written();
	memcpy(page_numbers, written_pages, written_count * sizeof(size_t));
	return written_count;
}

/* memory_clear_dirty - from now on, no page counts as written */
void memory_clear_dirty(void)
{
	collect_written();
	written_count = 0;
}

/* memory_clear_listed - the same, when nothing was written since the list */
void memory_clear_listed(void)
{
	/* listing protected every written page again: nothing is left to do */
	written_count = 0;
}

/*
 * memory_clear_written - the same again, when the caller has listed the
 * dirty pages and since then only the pages in @page_numbers were written
 */
void memory_clear_written(const size_t *page_numbers, size_t count)
{
	uintptr_t start, end;
	size_t i = 0;

	/* with many pages, one request for the whole block is quicker */
	if (count > FEW_PAGES) {
		memory_clear_dirty();
		return;
	}
	/* pages next to each other are protected again with one request */
	while (i < count) {
		start = block_start() + page_numbers[i] * MEMORY_PAGE_SIZE;
		end = start + MEMORY_PAGE_SIZE;
		i = i + 1;
		while (i < count && page_numbers[i] == page_numbers[i - 1] + 1) {
			end = end + MEMORY_PAGE_SIZE;
			i = i + 1;
		}
		collect_written_in(start, end);
	}
	written_count = 0;
}

/* memory_prepare_copy - call just before fork(): see memory.h */
void memory_prepare_copy(void)
{
	collect_written();
}

/* memory_continue_in_copy - call in the new process: see memory.h */
void memory_continue_in_copy(void)
{
	size_t count_at_fork = written_count;

	/* the protection did not come along, so every page looks written */
	close(protector);
	close(pagemap_file);
	dirty_start();
	collect_written();
	/* what really was written is what the original had found */
	written_count = count_at_fork;
}
