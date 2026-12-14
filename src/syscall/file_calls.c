/*
 * file_calls.c - the system calls that work on files
 *
 * They are carried out on the box's own file system. Linux never sees
 * them, except for the three descriptors that stand for the terminal.
 */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <sands/fs.h>
#include <sands/memory.h>
#include <sands/pipe.h>
#include <sands/process.h>
#include <sands/thread.h>

#include "calls.h"

/*
 * A few paths do not name files but services that programs expect from
 * the operating system. Returns true, and what to open, if @path is one.
 */
static bool is_device(const char *path, enum open_kind *kind)
{
	if (strcmp(path, "/dev/urandom") == 0 ||
	    strcmp(path, "/dev/random") == 0) {
		*kind = OPEN_RANDOM;
		return true;
	}
	if (strcmp(path, "/dev/null") == 0) {
		*kind = OPEN_NOTHING;
		return true;
	}
	return false;
}

/* open: returns a descriptor for the file at @path, creating it if asked */
long call_open(const char *path, int flags)
{
	enum open_kind device;
	int number, descriptor;

	if (is_device(path, &device))
		return process_open(device, 0, false);
	number = fs_lookup(process_current_directory(), path);

	if (number >= 0 && (flags & O_CREAT) && (flags & O_EXCL))
		return -EEXIST;		/* a new file was wanted */
	if (number == -ENOENT && (flags & O_CREAT))
		number = fs_create_file(process_current_directory(), path);
	if (number < 0)
		return number;

	if ((flags & O_DIRECTORY) && fs_kind_of(number) != FS_DIRECTORY)
		return -ENOTDIR;
	if (fs_kind_of(number) == FS_NAMED_PIPE)
		return call_open_named_pipe(number, flags);
	if (flags & O_TRUNC)
		fs_set_size(number, 0);	/* asked to start from an empty file */
	descriptor = process_open(OPEN_FILE, number, (flags & O_APPEND) != 0);
	if (descriptor >= 0) {
		process_open_file(descriptor)->open_flags = flags;
		process_mark_close_on_exec(descriptor, flags & O_CLOEXEC);
	}
	return descriptor;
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
	if (file->kind == OPEN_TERMINAL)
		return read(file->number, buffer, count);
	if (call_reads_pipe(file))
		return call_read_pipe(file, buffer, count);
	if (file->kind == OPEN_RANDOM)
		return getrandom(buffer, count, 0);
	if (file->kind == OPEN_NOTHING)
		return 0;
	if (file->kind == OPEN_PIPE_WRITER)
		return -EBADF;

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
	if (file->kind == OPEN_TERMINAL) {
		/* first print what we ourselves hold back, to keep the order */
		fflush(NULL);
		return write(file->number, buffer, count);
	}
	if (call_writes_pipe(file))
		return call_write_pipe(file, buffer, count);
	if (file->kind == OPEN_RANDOM || file->kind == OPEN_NOTHING)
		return count;
	if (file->kind == OPEN_PIPE_READER)
		return -EBADF;

	if (file->appends)
		file->position = fs_size_of(file->number);
	done = fs_write_at(file->number, buffer, count, file->position);
	if (done > 0)
		file->position = file->position + done;
	return done;
}

/* lseek: moves the open file's position; returns the new position */
long call_seek(int descriptor, long offset, int from)
{
	struct open_file *file = process_open_file(descriptor);
	long position;

	if (file == NULL)
		return -EBADF;
	if (file->kind != OPEN_FILE)
		return -ESPIPE;		/* "that has no positions" */

	if (from == SEEK_SET)
		position = offset;
	else if (from == SEEK_CUR)
		position = file->position + offset;
	else if (from == SEEK_END)
		position = fs_size_of(file->number) + offset;
	else
		return -EINVAL;
	if (position < 0)
		return -EINVAL;
	file->position = position;
	return position;
}

/* fills in what the "stat" calls report about file or directory @number */
static void describe(int number, struct stat *description)
{
	memset(description, 0, sizeof(*description));
	description->st_ino = number;
	description->st_nlink = 1;
	description->st_size = fs_size_of(number);
	description->st_blksize = MEMORY_PAGE_SIZE;
	/* programs such as git compare this time to notice changed files */
	description->st_mtim.tv_sec = fs_changed_at(number) / 1000000000L;
	description->st_mtim.tv_nsec = fs_changed_at(number) % 1000000000L;
	description->st_ctim = description->st_mtim;
	/* the kind, plus who may read, write and enter it */
	if (fs_kind_of(number) == FS_DIRECTORY)
		description->st_mode = S_IFDIR | 0755;
	else if (fs_kind_of(number) == FS_NAMED_PIPE)
		description->st_mode = S_IFIFO | 0600;
	else if (fs_is_executable(number))
		description->st_mode = S_IFREG | 0755;
	else
		description->st_mode = S_IFREG | 0644;
}

/* fstat: describes an open file */
long call_describe_open(int descriptor, struct stat *description)
{
	struct open_file *file = process_open_file(descriptor);

	if (file == NULL)
		return -EBADF;
	if (file->kind == OPEN_TERMINAL) {
		if (fstat(file->number, description) != 0)
			return -errno;
		return 0;
	}
	if (file->kind != OPEN_FILE) {
		/* all a program needs to know is which kind of thing it is */
		memset(description, 0, sizeof(*description));
		description->st_mode = S_IFCHR | 0666;
		if (call_reads_pipe(file) || call_writes_pipe(file))
			description->st_mode = S_IFIFO | 0600;
		return 0;
	}
	describe(file->number, description);
	return 0;
}

/* stat: describes the file at @path */
long call_describe_path(const char *path, struct stat *description)
{
	int number = fs_lookup(process_current_directory(), path);

	if (number < 0)
		return number;
	describe(number, description);
	return 0;
}

/* unlink and rmdir: removes the file or empty directory at @path */
long call_delete(const char *path)
{
	int number = fs_lookup(process_current_directory(), path);

	if (number >= 0 && fs_kind_of(number) == FS_NAMED_PIPE)
		call_forget_named_pipe(fs_pipe_of(number));
	return fs_delete(process_current_directory(), path);
}

/* mkdir: makes a directory at @path */
long call_make_directory(const char *path)
{
	int number = fs_create_directory(process_current_directory(), path);

	if (number < 0)
		return number;
	return 0;
}

/* chdir: makes the directory at @path the one relative paths start from */
long call_change_directory(const char *path)
{
	int number = fs_lookup(process_current_directory(), path);

	if (number < 0)
		return number;
	if (fs_kind_of(number) != FS_DIRECTORY)
		return -ENOTDIR;
	process_set_current_directory(number);
	return 0;
}

/* getcwd: writes the path of the current directory; returns its length */
long call_current_directory(char *path, size_t size)
{
	int result = fs_path_of(process_current_directory(), path, size);

	if (result < 0)
		return result;
	return strlen(path) + 1;
}

/* how Linux lays out one name when a program lists a directory */
struct listed_name {
	unsigned long	number;
	long		next_position;
	unsigned short	record_size;	/* of the whole record, with name */
	unsigned char	kind;		/* DT_DIR or DT_REG */
	char		name[];
};

/* getdents64: fills @buffer with the next names of an open directory */
long call_list_directory(int descriptor, char *buffer, size_t size)
{
	struct open_file *file = process_open_file(descriptor);
	struct listed_name *listed;
	char name[FS_NAME_SIZE];
	size_t used = 0;
	size_t position, record_size;
	int number;

	if (file == NULL || file->kind != OPEN_FILE)
		return -EBADF;
	for (;;) {
		position = file->position;
		number = fs_next_entry(file->number, &position, name);
		if (number <= 0)
			break;
		/* records must start at multiples of 8 bytes */
		record_size = sizeof(*listed) + strlen(name) + 1;
		record_size = record_size + 8 - record_size % 8;
		if (used + record_size > size)
			break;		/* the rest comes with the next call */

		listed = (struct listed_name *)(buffer + used);
		listed->number = number;
		listed->next_position = position;
		listed->record_size = record_size;
		listed->kind = DT_REG;
		if (fs_kind_of(number) == FS_DIRECTORY)
			listed->kind = DT_DIR;
		strcpy(listed->name, name);
		used = used + record_size;
		file->position = position;
	}
	if (number < 0)
		return number;
	return used;
}

/* rename: gives the file at @old_path the path @new_path */
long call_rename(const char *old_path, const char *new_path)
{
	return fs_rename(process_current_directory(), old_path, new_path);
}

/* pipe: makes a pipe and stores its two descriptors, reader first */
long call_make_pipe(int *descriptors, int flags)
{
	int pipe = pipe_create();

	if (pipe < 0)
		return pipe;
	descriptors[0] = process_open(OPEN_PIPE_READER, pipe, false);
	descriptors[1] = process_open(OPEN_PIPE_WRITER, pipe, false);
	process_mark_close_on_exec(descriptors[0], flags & O_CLOEXEC);
	process_mark_close_on_exec(descriptors[1], flags & O_CLOEXEC);
	return 0;
}

/* dup and dup2: a second descriptor for the same open file */
long call_duplicate(int descriptor, int wanted)
{
	return process_duplicate(descriptor, wanted);
}

/* pread64: reads from a given offset, leaving the file's position alone */
long call_read_at(int descriptor, void *buffer, size_t count, size_t offset)
{
	struct open_file *file = process_open_file(descriptor);

	if (file == NULL || file->kind != OPEN_FILE)
		return -EBADF;
	return fs_read_at(file->number, buffer, count, offset);
}

/* access: tells whether there is a file at @path */
long call_check_path(const char *path)
{
	int number = fs_lookup(process_current_directory(), path);

	if (number < 0)
		return number;
	return 0;
}

/*
 * chmod: of who may do what with the file at @path, the box keeps one
 * thing only: whether the file may be run as a program.
 */
long call_set_mode(const char *path, unsigned int mode)
{
	int number = fs_lookup(process_current_directory(), path);

	if (number < 0)
		return number;
	if (fs_kind_of(number) == FS_FILE)
		fs_set_executable(number, (mode & S_IXUSR) != 0);
	return 0;
}

/* ftruncate: makes an open file hold exactly @size bytes */
long call_set_open_size(int descriptor, size_t size)
{
	struct open_file *file = process_open_file(descriptor);

	if (file == NULL || file->kind != OPEN_FILE)
		return -EBADF;
	fs_set_size(file->number, size);
	return 0;
}

/* truncate: the same for the file at @path */
long call_set_size(const char *path, size_t size)
{
	int number = fs_lookup(process_current_directory(), path);

	if (number < 0)
		return number;
	fs_set_size(number, size);
	return 0;
}

/* fcntl(F_DUPFD): a second descriptor, numbered @lowest or higher */
long call_duplicate_from(int descriptor, int lowest)
{
	return process_duplicate_from(descriptor, lowest);
}

/* what of the asked-for @events can happen on @descriptor right now */
static short ready_events(int descriptor, short events)
{
	struct open_file *file = process_open_file(descriptor);
	/* files and the terminal can always be read and written */
	short ready = events & (POLLIN | POLLOUT);

	if (file == NULL)
		return POLLNVAL;	/* "that is not an open file" */
	if (call_reads_pipe(file) && !pipe_can_read(file->number))
		ready = ready & ~POLLIN;
	if (call_writes_pipe(file) && !pipe_can_write(file->number))
		ready = ready & ~POLLOUT;
	return ready;
}

/*
 * poll: tells which of some open files can be read or written now. If none
 * can, lets other threads run and looks again, for at most @timeout
 * milliseconds (forever if that is negative).
 */
long call_poll(struct pollfd *asked, long count, int timeout)
{
	struct timespec start, now;
	long ready, elapsed, i;

	clock_gettime(CLOCK_MONOTONIC, &start);
	for (;;) {
		ready = 0;
		for (i = 0; i < count; i++) {
			asked[i].revents = ready_events(asked[i].fd,
							asked[i].events);
			if (asked[i].revents != 0)
				ready = ready + 1;
		}
		clock_gettime(CLOCK_MONOTONIC, &now);
		elapsed = (now.tv_sec - start.tv_sec) * 1000 +
			  (now.tv_nsec - start.tv_nsec) / 1000000;
		if (ready > 0 || (timeout >= 0 && elapsed >= timeout))
			return ready;
		if (timeout < 0)
			thread_yield_waiting();	/* only others can help */
		else
			thread_yield();
	}
}
