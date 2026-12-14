/*
 * test_fork_program.c - a program that calls fork() gets what it expects:
 * the child's changes to memory do not show in the parent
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
	if (box_start("/bin/fork_libc") < 0) {
		puts("could not start /bin/fork_libc");
		return 1;
	}
	while (box_run())
		;
	return 0;
}
