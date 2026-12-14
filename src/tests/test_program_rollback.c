/*
 * test_program_rollback.c - a loaded program is committed and checked out
 * like anything else in the box
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>

int main(void)
{
	struct snap *snap_after_two;

	box_init();
	if (box_load("build/guest/counter") < 0) {
		puts("could not load build/guest/counter");
		return 1;
	}
	box_run();
	box_run();

	puts("commit");
	snap_after_two = box_commit();
	box_run();
	box_run();

	puts("checkout");
	box_checkout(snap_after_two);
	box_run();
	return 0;
}
