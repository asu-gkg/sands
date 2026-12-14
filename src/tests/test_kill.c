/*
 * test_kill.c - a program in the box starts a child that never ends,
 * sleeps a little, kills the child, and learns from "wait" that it was
 * killed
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
	if (box_start("/bin/kill_libc") < 0) {
		puts("could not start /bin/kill_libc");
		return 1;
	}
	while (box_run())
		;
	return 0;
}
