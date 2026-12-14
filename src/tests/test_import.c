/*
 * test_import.c - a directory tree is copied from the real machine into the
 * box, and a program found in it is started from the box's own copy
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/fs.h>

/* prints the names in the box's directory at @path, with file sizes */
static void list(const char *path)
{
	char name[FS_NAME_SIZE];
	size_t position = 0;
	int directory = fs_lookup(FS_TOP, path);
	int number;

	printf("%s in the box holds:\n", path);
	for (;;) {
		number = fs_next_entry(directory, &position, name);
		if (number <= 0)
			break;
		printf("  %-14s %7zu bytes\n", name, fs_size_of(number));
	}
}

int main(void)
{
	box_init();
	if (box_import("build/guest", "/bin") < 0) {
		puts("could not import build/guest");
		return 1;
	}
	list("/bin");

	puts("starting /bin/hello_libc from the box's file system:");
	if (box_start("/bin/hello_libc") < 0) {
		puts("could not start it");
		return 1;
	}
	while (box_run())
		;
	printf("the box's snapshots would now store %zu KB at most\n",
	       box_snap_size(box_commit()) / 1024);
	printf("the store really holds %zu KB, since equal pages are shared\n",
	       box_stored_size() / 1024);
	return 0;
}
