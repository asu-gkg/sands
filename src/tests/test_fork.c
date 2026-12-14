/*
 * test_fork.c - after a fork, the copy and the original each have their own
 * box, and the copy can still use snapshots taken before the fork
 */

#include <stdio.h>

#include <sands/box.h>

int main(void)
{
	struct snap *snap_with_one;
	int *number;
	int copy_id;

	box_init();
	number = box_mem();
	*number = 1;
	snap_with_one = box_commit();

	copy_id = box_fork();
	if (copy_id == 0) {
		/* this is the copy */
		*number = 2;
		box_commit();
		printf("copy:     wrote %d and committed\n", *number);
		box_checkout(snap_with_one);
		printf("copy:     checked out the old snapshot, sees %d\n",
		       *number);
		return 0;
	}

	box_wait(copy_id);
	printf("original: still sees %d\n", *number);
	return 0;
}
