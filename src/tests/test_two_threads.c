/*
 * test_two_threads.c - several threads in one box are committed and checked out
 * together, and a thread that has finished stays finished
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/thread.h>

/* what the threads share; it lives in the box's data */
struct log {
	int	line_count;
};

/* runs for one turn only: returning from the program ends the thread */
static void setup_program(void)
{
	printf("  setup:   created the log, exiting\n");
}

/* adds one line to the log on every turn */
static void writer_program(void)
{
	struct log *log = box_mem();

	for (;;) {
		log->line_count = log->line_count + 1;
		printf("  writer:  wrote line %d\n", log->line_count);
		thread_yield();
	}
}

/* reports the length of the log on every turn */
static void counter_program(void)
{
	struct log *log = box_mem();

	for (;;) {
		printf("  counter: log has %d lines\n", log->line_count);
		thread_yield();
	}
}

int main(void)
{
	struct snap *snap_after_two_lines;

	box_init();
	thread_spawn(setup_program);
	thread_spawn(writer_program);
	thread_spawn(counter_program);

	box_run();
	box_run();

	puts("commit");
	snap_after_two_lines = box_commit();
	box_run();
	box_run();

	puts("checkout");
	box_checkout(snap_after_two_lines);
	box_run();
	return 0;
}
