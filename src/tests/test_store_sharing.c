/*
 * test_store_sharing.c - two branches that write the same content share it
 *
 *	first ---- second	writes "same text" into page 1
 *	     \---- third	writes "same text" into page 1 as well
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/memory.h>

static void show_stored_pages(const char *when, int expected)
{
	size_t stored_pages = box_stored_size() / MEMORY_PAGE_SIZE;

	printf("%-34s %zu pages stored (expected %d)\n", when, stored_pages,
	       expected);
}

/* writes @text at the start of one page of the box's data and commits */
static struct snap *write_page_and_commit(int page_number, const char *text)
{
	char *data = box_mem();

	strcpy(data + page_number * MEMORY_PAGE_SIZE, text);
	return box_commit();
}

int main(void)
{
	struct snap *first, *second, *third;

	box_init();
	first = write_page_and_commit(0, "the start");
	show_stored_pages("first:", 1);

	second = write_page_and_commit(1, "same text");
	show_stored_pages("second adds a page:", 2);

	box_checkout(first);
	third = write_page_and_commit(1, "same text");
	show_stored_pages("third writes the same content:", 2);

	box_release(second);
	show_stored_pages("second released, third has it:", 2);

	box_release(third);
	box_checkout(first);
	show_stored_pages("third gone too:", 1);
	return 0;
}
