/*
 * test_fork_unsupported.c - a fork child that needs its parent to run at
 * the same time makes the box give up with a message, not hang or go wrong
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
	if (box_start("/bin/fork_together_libc") < 0) {
		puts("could not start /bin/fork_together_libc");
		return 1;
	}
	while (box_run())
		;
	if (!box_gave_up()) {
		puts("WRONG: the box did not give up");
		return 1;
	}
	puts("ok: the box gave up");
	return 0;
}
