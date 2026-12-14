/*
 * test_shared_snapshot.c - the original checks out a snapshot that a copy
 * took after the fork
 */

#include <stdio.h>

#include <sands/box.h>

/* what the copy does: change the number, commit, and name the snapshot */
static void work_in_copy(int *number)
{
	struct snap *snap;

	*number = 2;
	snap = box_commit();
	box_tag("from the copy", snap);
	box_release(snap);
	printf("copy:     wrote %d, committed, tagged the snapshot\n", *number);
}

int main(void)
{
	struct snap *snap_from_copy;
	int *number;
	int copy_id;

	box_init();
	number = box_mem();
	*number = 1;
	box_commit();

	copy_id = box_fork();
	if (copy_id == 0) {
		work_in_copy(number);
		return 0;
	}
	box_wait(copy_id);
	printf("original: the copy has exited; number is still %d\n", *number);

	snap_from_copy = box_find_tag("from the copy");
	box_checkout(snap_from_copy);
	printf("original: checked out the copy's snapshot; number is %d\n",
	       *number);
	return 0;
}
