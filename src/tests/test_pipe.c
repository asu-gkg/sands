/*
 * test_pipe.c - a reader sleeps while the pipe is empty, a writer sleeps
 * while it is full, and the reader learns when the writer is gone
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/pipe.h>
#include <sands/thread.h>

static int the_pipe;

/* writes two short messages, then one that is larger than the pipe */
static void writer(void)
{
	static char large[10000];

	pipe_write(the_pipe, "first", 5);
	printf("  writer: wrote \"first\"\n");
	thread_yield();
	pipe_write(the_pipe, "second", 6);
	printf("  writer: wrote \"second\"\n");
	thread_yield();

	memset(large, 'x', sizeof(large));
	printf("  writer: writing %zu bytes, more than the pipe holds\n",
	       sizeof(large));
	pipe_write(the_pipe, large, sizeof(large));
	printf("  writer: all of it went through; leaving\n");
	pipe_drop_writer(the_pipe);
}

/* reads until the pipe is empty and has no writer left */
static void reader(void)
{
	char buffer[4096];
	long length;
	long total = 0;

	for (;;) {
		length = pipe_read(the_pipe, buffer, sizeof(buffer));
		if (length == 0)
			break;
		total = total + length;
		if (length < 20)
			printf("  reader: got \"%.*s\"\n", (int)length, buffer);
		else
			printf("  reader: got %ld bytes\n", length);
	}
	printf("  reader: the writer is gone; %ld bytes in all\n", total);
	pipe_drop_reader(the_pipe);
}

int main(void)
{
	box_init();
	the_pipe = pipe_create();
	thread_spawn(reader);
	thread_spawn(writer);
	while (box_run())
		;
	return 0;
}
