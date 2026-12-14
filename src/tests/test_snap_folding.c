/*
 * test_snap_folding.c - releasing the middle of a chain frees old versions
 *
 *	step 1 ---- step 2 ---- step 3 ---- step 4 ---- step 5
 *
 * Every step rewrites page 0 and writes one page of its own. Only step 5 is
 * kept, so the four older versions of page 0 are no longer needed.
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/memory.h>

#define STEP_COUNT	5

static char *page(int page_number)
{
	char *data = box_mem();

	return data + page_number * MEMORY_PAGE_SIZE;
}

static void show_stored_pages(const char *when, int expected)
{
	size_t stored_pages = box_stored_size() / MEMORY_PAGE_SIZE;

	printf("%-30s %zu pages stored (expected %d)\n", when, stored_pages,
	       expected);
}

int main(void)
{
	struct snap *steps[STEP_COUNT + 1];
	int step;

	box_init();
	for (step = 1; step <= STEP_COUNT; step++) {
		sprintf(page(0), "version %d", step);
		sprintf(page(step), "note %d", step);
		steps[step] = box_commit();
	}
	show_stored_pages("five steps, all kept:", 10);

	for (step = 1; step < STEP_COUNT; step++)
		box_release(steps[step]);
	show_stored_pages("steps 1 to 4 released:", 6);

	/* spoil the memory, then check that step 5 still restores fully */
	strcpy(page(0), "garbage");
	strcpy(page(1), "garbage");
	box_checkout(steps[STEP_COUNT]);
	printf("after checkout of step 5: page 0 is \"%s\", page 1 is \"%s\"\n",
	       page(0), page(1));
	return 0;
}
