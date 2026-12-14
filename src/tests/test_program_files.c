/*
 * test_program_files.c - files that a program writes and deletes are
 * committed and checked out with the box
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/fs.h>

#define PATH	"/work/notes.txt"

/* what the host itself sees in the box's file system */
static void show_host_view(const char *when)
{
	int number = fs_lookup(FS_TOP, PATH);

	if (number < 0)
		printf("host, %s: %s does not exist\n", when, PATH);
	else
		printf("host, %s: %s holds %zu bytes\n", when, PATH,
		       fs_size_of(number));
}

int main(void)
{
	struct snap *snap_with_file;

	box_init();
	if (box_load("build/guest/files_libc") < 0) {
		puts("could not load build/guest/files_libc");
		return 1;
	}

	box_run();	/* the program writes the file and pauses */
	show_host_view("after the program wrote");
	snap_with_file = box_commit();

	box_run();	/* the program deletes the file and pauses */
	show_host_view("after the program deleted");

	box_checkout(snap_with_file);
	show_host_view("after checkout");

	puts("the program runs on from the snapshot, and deletes it again:");
	box_run();
	return 0;
}
