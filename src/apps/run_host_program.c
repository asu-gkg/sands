/*
 * run_host_program.c - runs one of the machine's own programs in the box
 *
 * Usage, from the top directory of the project:
 *	build/run_host_program /usr/bin/busybox ls -l /bin
 *
 * The program, the dynamic loader and the libraries it needs are copied
 * into the box first, at the paths they have on the machine. Which
 * libraries those are is found out by asking the machine's "ldd".
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/fs.h>

/* makes every directory on the way to @path in the box */
static void make_directories_for(const char *path)
{
	char partial[512];
	size_t i;

	for (i = 1; path[i] != '\0' && i < sizeof(partial) - 1; i++) {
		if (path[i] != '/')
			continue;
		memcpy(partial, path, i);
		partial[i] = '\0';
		fs_create_directory(FS_TOP, partial);
	}
}

static void import_file(const char *path)
{
	make_directories_for(path);
	if (box_import(path, path) < 0)
		printf("could not import %s\n", path);
}

/* imports every file that "ldd @program" lists with a full path */
static void import_libraries(const char *program)
{
	char command[600], line[600], *path, *end;
	FILE *listing;

	snprintf(command, sizeof(command), "ldd %s", program);
	listing = popen(command, "r");
	while (listing != NULL && fgets(line, sizeof(line), listing) != NULL) {
		path = strchr(line, '/');
		if (path == NULL)
			continue;
		end = strchr(path, ' ');
		if (end != NULL)
			*end = '\0';
		import_file(path);
	}
	if (listing != NULL)
		pclose(listing);
}

int main(int argument_count, char **arguments)
{
	const char *const *program_arguments;

	if (argument_count < 2) {
		puts("usage: run_host_program PROGRAM [ARGUMENTS]");
		return 1;
	}
	box_init();
	import_file(arguments[1]);
	import_libraries(arguments[1]);

	program_arguments = (const char *const *)&arguments[1];
	if (box_start_with(arguments[1], argument_count - 1,
			   program_arguments) < 0) {
		printf("could not start %s\n", arguments[1]);
		return 1;
	}
	while (box_run())
		;
	return 0;
}
