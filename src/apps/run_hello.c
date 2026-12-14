/*
 * run_hello.c - loads a separate executable file into the box and runs it
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>

int main(void)
{
	const char *path = "build/guest/hello";

	box_init();
	if (box_load(path) < 0) {
		printf("could not load %s\n", path);
		return 1;
	}

	puts("host: the program is loaded, running the box");
	box_run();
	puts("host: the box has nothing left to run");
	return 0;
}
