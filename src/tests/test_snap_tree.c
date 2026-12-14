/*
 * test_snap_tree.c - snapshots form a tree, and any of them can be restored
 *
 *	first ---- second
 *	     \---- third
 *
 * second and third are branches of first; each changed a different page.
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/memory.h>

static int *near_number;	/* in the first page of the box's data */
static int *far_number;		/* three pages further on */

static void show_numbers(const char *where, int near_expected, int far_expected)
{
	printf("%-14s near=%d far=%d   (expected near=%d far=%d)\n", where,
	       *near_number, *far_number, near_expected, far_expected);
}

int main(void)
{
	struct snap *first, *second, *third;
	char *data;

	box_init();
	data = box_mem();
	near_number = (int *)data;
	far_number = (int *)(data + 3 * MEMORY_PAGE_SIZE);

	*near_number = 1;
	*far_number = 1;
	first = box_commit();

	*far_number = 2;
	second = box_commit();

	/* go back to first and start another branch from it */
	box_checkout(first);
	*near_number = 3;
	third = box_commit();

	show_numbers("at third:", 3, 1);
	box_checkout(second);
	show_numbers("at second:", 1, 2);
	box_checkout(first);
	show_numbers("at first:", 1, 1);
	box_checkout(third);
	show_numbers("at third:", 3, 1);
	return 0;
}
