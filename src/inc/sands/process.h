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

struct open_file {
	bool	in_use;
	bool	is_terminal;	/* descriptors 0, 1 and 2: the real terminal */
	bool	appends;	/* every write goes to the end of the file */
	int	number;		/* the file system's number for the file */
	size_t	position;	/* where the next read or write takes place */
};

/* opens file @number; returns the new descriptor, or -EMFILE if none is free */
int process_open(int number, bool appends);
/* returns the open file behind @descriptor, or NULL if it is not open */
struct open_file *process_open_file(int descriptor);
/* closes @descriptor; returns 0, or -EBADF if it was not open */
int process_close(int descriptor);

/* the directory that the program's relative paths start from */
int process_current_directory(void);
void process_set_current_directory(int number);
