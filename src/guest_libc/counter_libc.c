/*
 * counter_libc.c - an ordinary C program that counts, using the C library
 *
 * It keeps a line of text in memory from malloc(), prints with printf(),
 * and lets others run with sched_yield(). Nothing in it knows about the box.
 */

#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
	char *line = malloc(64);
	int count = 0;

	for (;;) {
		count = count + 1;
		snprintf(line, 64, "the count is %d", count);
		printf("  program: %s\n", line);
		/* printf() may hold text back; make it come out now */
		fflush(stdout);
		sched_yield();
	}
}
