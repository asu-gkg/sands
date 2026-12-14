/*
 * test_program_dirs.c - a program changes directory, uses relative paths,
 * renames a file and lists directories; the host then sees the same tree
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/fs.h>

/* prints the full path and size of the file at @path, as the host sees it */
static void show_host_view(const char *path)
{
	char full_path[100];
	int number = fs_lookup(FS_TOP, path);

	if (number < 0) {
		printf("host: %s does not exist\n", path);
		return;
	}
	fs_path_of(number, full_path, sizeof(full_path));
	printf("host: %s holds %zu bytes\n", full_path, fs_size_of(number));
}

int main(void)
{
	box_init();
	if (box_load("build/guest/dirs_libc") < 0) {
		puts("could not load build/guest/dirs_libc");
		return 1;
	}
	while (box_run())
		;

	show_host_view("/src/main.c");
	show_host_view("/src/lib/util.c");
	show_host_view("/src/draft.c");
	return 0;
}
