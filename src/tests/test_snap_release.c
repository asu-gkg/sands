/*
 * test_snap_release.c - a released snapshot is freed, but only once nothing
 * else needs it
 *
 *	first ---- second ---- third
 *
 * Each snapshot stores exactly one page, and the three pages differ.
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/memory.h>

static void show_stored_pages(const char *when, int expected)
{
	size_t stored_pages = box_stored_size() / MEMORY_PAGE_SIZE;

	printf("%-36s %zu pages stored (expected %d)\n", when, stored_pages,
	       expected);
}

/* writes to one page of the box's data, differently for each, and commits */
static struct snap *change_page_and_commit(int page_number)
{
	char *data = box_mem();

	data[page_number * MEMORY_PAGE_SIZE] = 'a' + page_number;
	return box_commit();
}

int main(void)
{
	struct snap *first, *second, *third;

	box_init();
	first = change_page_and_commit(0);
	second = change_page_and_commit(1);
	third = change_page_and_commit(2);
	show_stored_pages("three snapshots:", 3);

	box_release(first);
	show_stored_pages("released first (second needs it):", 3);

	box_release(third);
	show_stored_pages("released third (box is at it):", 3);

	box_checkout(second);
	show_stored_pages("moved to second (third is freed):", 2);
	return 0;
}
