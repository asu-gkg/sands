/*
 * run_host_program.c - runs one of the machine's own programs in the box
 *
 * Usage, from the top directory of the project:
 *	build/run_host_program /usr/bin/busybox ls -l /bin
 *	build/run_host_program --import DIRECTORY PROGRAM ARGUMENTS
 *
 * The program, the dynamic loader and the libraries it needs are copied
 * into the box first, at the paths they have on the machine. Anything
 * else the program needs to find must be named with --import.
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/import.h>

int main(int argument_count, char **arguments)
{
	const char *const *program_arguments;
	int first = 1;

	box_init();
	/* "--import PATH" copies one more file or directory tree in */
	while (first + 1 < argument_count &&
	       strcmp(arguments[first], "--import") == 0) {
		import_at_same_path(arguments[first + 1]);
		first = first + 2;
	}
	if (first >= argument_count) {
		puts("usage: run_host_program [--import PATH]... PROGRAM ...");
		return 1;
	}
	import_program(arguments[first]);

	program_arguments = (const char *const *)&arguments[first];
	if (box_start_with(arguments[first], argument_count - first,
			   program_arguments) < 0) {
		printf("could not start %s\n", arguments[first]);
		return 1;
	}
	while (box_run())
		;
	return box_gave_up() ? 2 : 0;
}
