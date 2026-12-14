/*
 * test_libc_rollback.c - an ordinary C program, with printf and malloc, is
 * committed and checked out like anything else in the box
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>

int main(void)
{
	struct snap *snap_after_two;

	box_init();
	if (box_load("build/guest/counter_libc") < 0) {
		puts("could not load build/guest/counter_libc");
		return 1;
	}
	box_run();
	box_run();

	puts("commit");
	snap_after_two = box_commit();
	printf("(the snapshot stores %zu KB)\n",
	       box_snap_size(snap_after_two) / 1024);
	box_run();
	box_run();

	puts("checkout");
	box_checkout(snap_after_two);
	box_run();
	return 0;
}
