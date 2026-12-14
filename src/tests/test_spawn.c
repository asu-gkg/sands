/*
 * test_spawn.c - a program in the box starts other programs, waits for
 * them, and reads what one of them printed through a pipe
 *
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>

#include <sands/box.h>

int main(void)
{
	box_init();
	if (box_import("build/guest", "/bin") < 0) {
		puts("could not import build/guest");
		return 1;
	}
	if (box_start("/bin/spawn_libc") < 0) {
		puts("could not start /bin/spawn_libc");
		return 1;
	}
	while (box_run())
		;
	return 0;
}
