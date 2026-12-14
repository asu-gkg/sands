/*
 * file_calls.c - the system calls that work on files
 *
 * They are carried out on the box's own file system. Linux never sees
 * them, except for the three descriptors that stand for the terminal.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include <sands/fs.h>
#include <sands/process.h>

#include "calls.h"

/* open: returns a descriptor for the file at @path, creating it if asked */
long call_open(const char *path, int flags)
{
	int number = fs_lookup(path);

	if (number >= 0 && (flags & O_CREAT) && (flags & O_EXCL))
		return -EEXIST;		/* a new file was wanted */
	if (number == -ENOENT && (flags & O_CREAT))
		number = fs_create_file(path);
	if (number < 0)
		return number;

	if ((flags & O_DIRECTORY) && fs_kind_of(number) != FS_DIRECTORY)
		return -ENOTDIR;
	if (flags & O_TRUNC)
		fs_set_size(number, 0);	/* asked to start from an empty file */
	return process_open(number, (flags & O_APPEND) != 0);
}

/* close: gives the descriptor up */
long call_close(int descriptor)
{
	return process_close(descriptor);
}

/* read: copies the next bytes of the file to @buffer and moves on */
long call_read(int descriptor, void *buffer, size_t count)
{
	struct open_file *file = process_open_file(descriptor);
	long done;

	if (file == NULL)
		return -EBADF;
	if (file->is_terminal)
		return read(descriptor, buffer, count);

	done = fs_read_at(file->number, buffer, count, file->position);
	if (done > 0)
		file->position = file->position + done;
	return done;
}

/* write: copies @count bytes from @buffer into the file and moves on */
long call_write(int descriptor, const void *buffer, size_t count)
{
	struct open_file *file = process_open_file(descriptor);
	long done;

	if (file == NULL)
		return -EBADF;
	if (file->is_terminal) {
		/* first print what we ourselves hold back, to keep the order */
		fflush(NULL);
		return write(descriptor, buffer, count);
	}

	if (file->appends)
		file->position = fs_size_of(file->number);
	done = fs_write_at(file->number, buffer, count, file->position);
	if (done > 0)
		file->position = file->position + done;
	return done;
}
