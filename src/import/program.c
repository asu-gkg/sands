/*
 * program.c - copying one of the machine's programs into the box, with
 * everything it needs to start
 */

#include <stdio.h>
#include <string.h>

#include <sands/fs.h>
#include <sands/import.h>

#define PATH_SIZE	1024

/* makes every directory on the way to @path in the box */
static void make_directories_for(const char *path)
{
	char partial[PATH_SIZE];
	size_t i;

	for (i = 1; path[i] != '\0' && i < PATH_SIZE - 1; i++) {
		if (path[i] != '/')
			continue;
		memcpy(partial, path, i);
		partial[i] = '\0';
		fs_create_directory(FS_TOP, partial);
	}
}

/* import_at_same_path - copies @path to the same path in the box */
int import_at_same_path(const char *path)
{
	make_directories_for(path);
	return import_from_host(path, path);
}

/* imports every file that "ldd @program" lists with a full path */
static void import_libraries(const char *program)
{
	char command[PATH_SIZE + 8], line[PATH_SIZE], *path, *end;
	FILE *listing;

	snprintf(command, sizeof(command), "ldd %s", program);
	listing = popen(command, "r");
	if (listing == NULL)
		return;
	while (fgets(line, sizeof(line), listing) != NULL) {
		/* a line: "libc.so.6 => /lib/.../libc.so.6 (0x7f..)" */
		path = strchr(line, '/');
		if (path == NULL)
			continue;
		end = strchr(path, ' ');
		if (end != NULL)
			*end = '\0';
		import_at_same_path(path);
	}
	pclose(listing);
}

/* import_program - copies a program, its loader and its libraries */
int import_program(const char *path)
{
	int result = import_at_same_path(path);

	if (result < 0)
		return result;
	import_libraries(path);
	return 0;
}
