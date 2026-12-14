/*
 * pipe_calls.c - reading and writing the ends of a pipe
 *
 * A descriptor for a pipe can read it, write it, or (for a named pipe
 * opened that way) both. If it was opened with O_NONBLOCK, a call that
 * would have to wait returns -EAGAIN at once instead.
 */

#include <errno.h>
#include <fcntl.h>

#include <sands/pipe.h>
#include <sands/process.h>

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
	if (file->open_flags & O_NONBLOCK)
		return pipe_put(file->number, buffer, count);
	return pipe_write(file->number, buffer, count);
}
