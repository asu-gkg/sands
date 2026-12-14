/*
 * test_dirty_pages.c - the block reports exactly the pages that were written
 */

#include <stdio.h>
#include <stdlib.h>

#include <sands/memory.h>

/* prints the numbers of the pages written since the last clear */
static void show_dirty_pages(const char *when)
{
	size_t *page_numbers = malloc(memory_page_count() * sizeof(size_t));
	size_t dirty_count = memory_list_dirty_pages(page_numbers);
	size_t i;

	printf("%-26s %zu dirty:", when, dirty_count);
	for (i = 0; i < dirty_count; i++)
		printf(" %zu", page_numbers[i]);
	printf("\n");
	free(page_numbers);
}

/* writes one byte somewhere in page @page_number */
static void write_to_page(size_t page_number)
{
	char *page = memory_page(page_number);

	page[100] = 'x';
}

int main(void)
{
	memory_create(8 * MEMORY_PAGE_SIZE);
	printf("the block has %zu pages\n", memory_page_count());

	memory_clear_dirty();
	show_dirty_pages("nothing written:");

	write_to_page(1);
	write_to_page(4);
	write_to_page(6);
	show_dirty_pages("wrote pages 1, 4 and 6:");

	memory_clear_dirty();
	show_dirty_pages("after clearing:");

	write_to_page(4);
	show_dirty_pages("wrote page 4 again:");
	return 0;
}
