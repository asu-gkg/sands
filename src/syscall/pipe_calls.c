/*
 * pipe_calls.c - reading and writing the ends of a pipe
 *
 * A descriptor for a pipe can read it, write it, or (for a named pipe
 * opened that way) both. If it was opened with O_NONBLOCK, a call that
 * would have to wait returns -EAGAIN at once instead.
 */

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <sands/fs.h>
#include <sands/pipe.h>
#include <sands/process.h>
#include <sands/thread.h>

#include "calls.h"

bool call_reads_pipe(const struct open_file *file)
{
	return file->kind == OPEN_PIPE_READER || file->kind == OPEN_PIPE_BOTH;
}

bool call_writes_pipe(const struct open_file *file)
{
	return file->kind == OPEN_PIPE_WRITER || file->kind == OPEN_PIPE_BOTH;
}

long call_read_pipe(struct open_file *file, void *buffer, size_t count)
{
	if (file->open_flags & O_NONBLOCK)
		return pipe_take(file->number, buffer, count);
	return pipe_read(file->number, buffer, count);
}

long call_write_pipe(struct open_file *file, const void *buffer, size_t count)
{
	long done;

	if ((file->open_flags & O_NONBLOCK) == 0)
		return pipe_write(file->number, buffer, count);
	done = pipe_put(file->number, buffer, count);
	if (done == -EAGAIN) {
		/*
		 * Full. On Linux the reader runs at the same time and has
		 * usually made room by now; here it must get a turn first.
		 */
		thread_yield();
		done = pipe_put(file->number, buffer, count);
	}
	return done;
}

/*
 * mknod: the one kind of special file the box can make is a named pipe.
 * The name itself counts as one reader and one writer of the pipe, so the
 * pipe and what is in it last for as long as the name does.
 */
long call_make_named_pipe(const char *path, unsigned int mode)
{
	int pipe, number;

	if (!S_ISFIFO(mode))
		return -EPERM;		/* "that is not allowed" */
	pipe = pipe_create();
	if (pipe < 0)
		return pipe;
	number = fs_create_named_pipe(process_current_directory(), path,
				      pipe);
	if (number < 0) {
		call_forget_named_pipe(pipe);
		return number;
	}
	return 0;
}

/* the name of a named pipe is gone: it no longer reads and writes @pipe */
void call_forget_named_pipe(int pipe)
{
	pipe_drop_reader(pipe);
	pipe_drop_writer(pipe);
}

/* open, for a named pipe: to read it, to write it, or both, as @flags say */
long call_open_named_pipe(int number, int flags)
{
	int pipe = fs_pipe_of(number);
	enum open_kind kind = OPEN_PIPE_BOTH;
	int descriptor;

	if ((flags & O_ACCMODE) == O_RDONLY)
		kind = OPEN_PIPE_READER;
	if ((flags & O_ACCMODE) == O_WRONLY)
		kind = OPEN_PIPE_WRITER;
	descriptor = process_open(kind, pipe, false);
	if (descriptor < 0)
		return descriptor;

	if (kind != OPEN_PIPE_WRITER)
		pipe_add_reader(pipe);
	if (kind != OPEN_PIPE_READER)
		pipe_add_writer(pipe);
	process_open_file(descriptor)->open_flags = flags;
	process_mark_close_on_exec(descriptor, flags & O_CLOEXEC);
	return descriptor;
}
