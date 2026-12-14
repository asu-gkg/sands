/*
 * test_storage_limit.c - a commit that would exceed the limit is refused,
 * and works again once older snapshots are released
 *
 * Every commit stores a new version of the same page.
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/memory.h>

#define LIMIT_IN_PAGES	3

/* writes version @version of the first page of the box's data and commits */
static struct snap *write_version_and_commit(int version)
{
	char *data = box_mem();
	struct snap *snap;

	data[0] = 'a' + version;
	snap = box_commit();
	if (snap == NULL)
		printf("version %d: refused,  ", version);
	else
		printf("version %d: accepted, ", version);
	printf("%zu pages stored\n", box_stored_size() / MEMORY_PAGE_SIZE);
	return snap;
}

int main(void)
{
	struct snap *snaps[5];
	int i;

	box_init();
	box_set_storage_limit(LIMIT_IN_PAGES * MEMORY_PAGE_SIZE);
	printf("the limit is %d pages\n", LIMIT_IN_PAGES);

	for (i = 0; i < 4; i++)
		snaps[i] = write_version_and_commit(i);

	puts("releasing versions 0 and 1");
	box_release(snaps[0]);
	box_release(snaps[1]);
	printf("%zu pages stored\n", box_stored_size() / MEMORY_PAGE_SIZE);

	snaps[4] = write_version_and_commit(4);
	return 0;
}
