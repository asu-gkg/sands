/*
 * bench.c - how long the box's basic operations take
 *
 * Run it from the top directory of the project, after "make". Run it before
 * and after a change that is meant to make something faster.
 */

#include <stdio.h>
#include <time.h>

#include <sands/box.h>
#include <sands/thread.h>

static double now_in_ns(void)
{
	struct timespec time;

	clock_gettime(CLOCK_MONOTONIC, &time);
	return time.tv_sec * 1e9 + time.tv_nsec;
}

/* a thread built into this program: it only yields */
static void yield_forever(void)
{
	for (;;)
		thread_yield();
}

/* times @rounds calls of box_run(), each one turn for the only thread */
static void time_box_run(const char *what, int rounds)
{
	double start = now_in_ns();
	int i;

	for (i = 0; i < rounds; i++)
		box_run();
	printf("%-36s %7.0f ns\n", what, (now_in_ns() - start) / rounds);
}

/* times commit and checkout when one page changed in between */
static void time_snapshots(int rounds)
{
	char *data = box_mem();
	struct snap *base = box_commit();
	double start = now_in_ns();
	int i;

	for (i = 0; i < rounds; i++) {
		data[0] = (char)i;
		box_release(box_commit());
	}
	printf("%-36s %7.0f ns\n", "commit, one page changed:",
	       (now_in_ns() - start) / rounds);

	start = now_in_ns();
	for (i = 0; i < rounds; i++) {
		data[0] = (char)i;
		box_checkout(base);
	}
	printf("%-36s %7.0f ns\n", "checkout, one page changed:",
	       (now_in_ns() - start) / rounds);
}

int main(int argument_count, char **arguments)
{
	box_init();
	if (argument_count > 1) {
		/* given a program: time a system call made inside the box */
		if (box_load(arguments[1]) < 0)
			return 1;
		box_run();
		time_box_run("program yields by system call:", 200000);
		return 0;
	}
	thread_spawn(yield_forever);
	box_run();
	time_box_run("built-in thread yields:", 200000);
	time_snapshots(5000);
	return 0;
}
