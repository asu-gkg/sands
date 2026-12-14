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

/* wakes whoever sleeps on this pipe; they check again what they wait for */
static void wake_sleepers(struct pipe *pipe)
{
	if (pipe->sleeping_reader != NO_THREAD)
		thread_wake(pipe->sleeping_reader);
	if (pipe->sleeping_writer != NO_THREAD)
		thread_wake(pipe->sleeping_writer);
	pipe->sleeping_reader = NO_THREAD;
	pipe->sleeping_writer = NO_THREAD;
}

/* gives the pipe up once nobody reads or writes it any more */
static void free_if_unused(struct pipe *pipe)
{
	if (pipe->reader_count > 0 || pipe->writer_count > 0)
		return;
	block_free(pipe->block);
	pipe->in_use = false;
}

void pipe_add_reader(int pipe)
{
	pipes[pipe].reader_count = pipes[pipe].reader_count + 1;
}

void pipe_add_writer(int pipe)
{
	pipes[pipe].writer_count = pipes[pipe].writer_count + 1;
}

/* pipe_drop_reader - a reader leaves; writers must learn if it was the last */
void pipe_drop_reader(int pipe)
{
	pipes[pipe].reader_count = pipes[pipe].reader_count - 1;
	wake_sleepers(&pipes[pipe]);
	free_if_unused(&pipes[pipe]);
}

/* pipe_drop_writer - a writer leaves; readers must learn if it was the last */
void pipe_drop_writer(int pipe)
{
	pipes[pipe].writer_count = pipes[pipe].writer_count - 1;
	wake_sleepers(&pipes[pipe]);
	free_if_unused(&pipes[pipe]);
}

/* copies one byte out of the ring, or into it */
static char take_byte(struct pipe *pipe)
{
	char *ring = block_address(pipe->block);
	char byte = ring[pipe->start];

	pipe->start = (pipe->start + 1) % BLOCK_SIZE;
	pipe->length = pipe->length - 1;
	return byte;
}

static void add_byte(struct pipe *pipe, char byte)
{
	char *ring = block_address(pipe->block);

	ring[(pipe->start + pipe->length) % BLOCK_SIZE] = byte;
	pipe->length = pipe->length + 1;
}

/* pipe_read - takes up to @count bytes out, sleeping while it is empty */
long pipe_read(int pipe_number, void *buffer, size_t count)
{
	struct pipe *pipe = &pipes[pipe_number];
	char *destination = buffer;
	size_t done = 0;

	while (pipe->length == 0) {
		if (pipe->writer_count == 0)
			return 0;	/* empty, and nothing more will come */
		pipe->sleeping_reader = thread_self();
		thread_sleep();
	}
	while (done < count && pipe->length > 0) {
		destination[done] = take_byte(pipe);
		done = done + 1;
	}
	wake_sleepers(pipe);	/* a writer may have waited for this room */
	return done;
}

/* pipe_write - puts @count bytes in, sleeping whenever it is full */
long pipe_write(int pipe_number, const void *buffer, size_t count)
{
	struct pipe *pipe = &pipes[pipe_number];
	const char *source = buffer;
	size_t done = 0;

	while (done < count) {
		if (pipe->reader_count == 0)
			return -EPIPE;	/* "nobody will ever read this" */
		if (pipe->length == BLOCK_SIZE) {
			wake_sleepers(pipe);
			pipe->sleeping_writer = thread_self();
			thread_sleep();
			continue;
		}
		add_byte(pipe, source[done]);
		done = done + 1;
	}
	wake_sleepers(pipe);	/* a reader may have waited for these bytes */
	return done;
}

/* pipe_can_read - there are bytes, or there never will be any more */
bool pipe_can_read(int pipe)
{
	return pipes[pipe].length > 0 || pipes[pipe].writer_count == 0;
}

/* pipe_can_write - there is room, or nobody is left to read */
bool pipe_can_write(int pipe)
{
	return pipes[pipe].length < BLOCK_SIZE || pipes[pipe].reader_count == 0;
}
