/*
 * run_program.c - runs any executable file inside the box until it exits
 *
 * Usage, from the top directory of the project:
 *	build/run_program build/guest/hello_libc
 */

#include <stdio.h>

#include <sands/box.h>

int main(int argument_count, char **arguments)
{
	const char *path = "build/guest/hello_libc";

	if (argument_count > 1)
		path = arguments[1];

	box_init();
	if (box_load(path) < 0) {
		printf("could not load %s\n", path);
		return 1;
	}

	/* keep giving the program turns until it has exited */
	while (box_run())
		;
	return 0;
}
