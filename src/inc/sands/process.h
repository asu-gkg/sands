/*
 * process.h - what the box keeps for the program running in it, apart from
 * its threads
 *
 * That is the program's heap: the stretch of memory right after the program
 * that it grows and shrinks to get room for its data. And its open files:
 * a program names a file it has opened by a small number, a "descriptor".
 *
 * This state lives in the box's memory, so it is committed and checked out
 * with everything else.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* how many bytes of the box's memory the process state needs */
size_t process_state_size(void);
/* tells the process where that memory is; it must start out as all zeroes */
void process_init(void *state_memory);

/*
 * The program's own memory lies between @start and @limit. The heap starts
 * empty at @start and grows upwards. Mapped memory (see below) is taken from
 * @limit downwards. The two may not meet.
 */
void process_set_heap(void *start, void *limit);
/*
 * Fills with zeroes everything the last program used, from @space_start up
 * to the end of its heap and all its mapped memory, so that the next
 * program to be loaded finds the memory as a fresh one would.
 */
void process_clear_memory(void *space_start);
/*
 * Moves the end of the heap to @wanted, if that lies between its start and
 * its limit. Returns where the heap ends afterwards. This is what the "brk"
 * system call does.
 */
void *process_move_heap_end(void *wanted);

/*
 * Mapped memory: whole pages of zeroes that a program asks for one piece at
 * a time, usually for large allocations. This is what "mmap" gives out.
 * Returns the start of @size bytes, or NULL if there is no room.
 */
void *process_map_memory(size_t size);
/* takes @size bytes at @start back; this is what "munmap" does */
void process_unmap_memory(void *start, size_t size);

/* how many files a program can have open at once */
#define PROCESS_MOST_OPEN_FILES	64

/* the things a descriptor can stand for */
enum open_kind {
	OPEN_FILE,		/* a file of the box's file system */
	OPEN_TERMINAL,		/* the real terminal */
	OPEN_PIPE_READER,	/* the reading end of a pipe */
	OPEN_PIPE_WRITER,	/* the writing end of a pipe */
	OPEN_RANDOM,		/* /dev/urandom: reads give random bytes */
	OPEN_NOTHING,		/* /dev/null: reads give nothing, writes go */
};

/*
 * An open file. Several descriptors can stand for the same one, after a
 * duplication; they then share its position.
 */
struct open_file {
	int		holder_count;	/* its descriptors; 0 if unused */
	enum open_kind	kind;
	bool		appends;	/* every write goes to the end */
	int		open_flags;	/* how it was opened: to read, to write */
	/* the file's number, the pipe's number, or the terminal's descriptor */
	int		number;
	size_t		position;	/* of the next read or write */
};

/* opens something new; returns its descriptor, or -EMFILE if none is free */
int process_open(enum open_kind kind, int number, bool appends);
/* returns the open file behind @descriptor, or NULL if it is not open */
struct open_file *process_open_file(int descriptor);
/* closes @descriptor; returns 0, or -EBADF if it was not open */
int process_close(int descriptor);
/*
 * Makes a second descriptor for what @descriptor stands for: number @wanted
 * (closing what was there), or the lowest free one if @wanted is -1.
 * Returns the new descriptor.
 */
int process_duplicate(int descriptor, int wanted);
/* the same, but the new descriptor is the lowest free one from @lowest up */
int process_duplicate_from(int descriptor, int lowest);

/* the directory that the program's relative paths start from */
int process_current_directory(void);
void process_set_current_directory(int number);
