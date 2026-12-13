/*
 * test_rollback.c - commit a running guest, let it run on, then go back
 */

#include <stdio.h>

#include <sands/box.h>

static void guest(void)
{
	int *count_in_mem = box_mem();	/* lives in the box's memory */
	int count_on_stack = 0;		/* lives on the box's stack */

	for (;;) {
		++*count_in_mem;
		++count_on_stack;
		printf("  guest: count_in_mem=%d count_on_stack=%d\n",
		       *count_in_mem, count_on_stack);
		box_yield();
	}
}

int main(void)
{
	struct snap *snap;

	box_init(guest);
	box_run();
	box_run();

	puts("commit");
	snap = box_commit();
	box_run();
	box_run();

	puts("checkout");
	box_checkout(snap);
	box_run();
	return 0;
}
