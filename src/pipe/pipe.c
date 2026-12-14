/*
 * pipe.c - pipes: what one program writes in, another reads out
 *
 * A pipe's bytes sit in one block, used as a ring: reading takes from
 * @start, writing adds after the @length bytes that are there, and both
 * wrap around at the end of the block.
 */

#include <errno.h>
#include <stdbool.h>

#include <sands/blocks.h>
#include <sands/pipe.h>
#include <sands/thread.h>

#define PIPE_COUNT	16
#define NO_THREAD	(-1)

struct pipe {
	bool	in_use;
	int	block;		/* the block that holds the bytes */
	size_t	start;		/* where the oldest byte is */
	size_t	length;		/* how many bytes are waiting */
	int	reader_count;
	int	writer_count;
	int	sleeping_reader;	/* a thread to wake when bytes arrive */
	int	sleeping_writer;	/* a thread to wake when room appears */
};

static struct pipe *pipes;	/* PIPE_COUNT of them, in the box's memory */

size_t pipe_area_size(void)
{
	return PIPE_COUNT * sizeof(struct pipe);
}

void pipe_area_init(void *memory)
{
	pipes = memory;
}

/* pipe_create - makes a pipe with one reader and one writer */
int pipe_create(void)
{
	int number;

	for (number = 0; number < PIPE_COUNT; number++) {
		if (pipes[number].in_use)
			continue;
		pipes[number].block = block_alloc();
		if (pipes[number].block < 0)
			return -ENFILE;
		pipes[number].in_use = true;
		pipes[number].start = 0;
		pipes[number].length = 0;
		pipes[number].reader_count = 1;
		pipes[number].writer_count = 1;
		pipes[number].sleeping_reader = NO_THREAD;
		pipes[number].sleeping_writer = NO_THREAD;
		return number;
	}
	return -ENFILE;		/* "too many open files in the system" */
}
