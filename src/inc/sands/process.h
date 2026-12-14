/*
 * process.h - the programs running in the box
 *
 * Each running program is a process. A process has a number (1, 2, ...), a
 * thread that runs it, a space in the box's memory for the program and its
 * data, a table of open files, a current directory, and a parent: the
 * process that started it.
 *
 * All of this lives in the box's memory, so it is committed and checked out
 * with everything else.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* how many processes there can be at once */
#define PROCESS_MAX	8

/* how many bytes of the box's memory the process table needs */
size_t process_state_size(void);
/*
 * Tells the processes where that memory is (all zeroes at first), and where
 * their spaces are: PROCESS_MAX stretches of @space_size bytes at @spaces.
 */
void process_init(void *state_memory, void *spaces, size_t space_size);

/*
 * Makes a new process and returns its number, or -EAGAIN if there are too
 * many. With @parent 0 it starts with only the terminal open. Otherwise it
 * starts with the parent's open files and current directory, and borrows
 * the parent's memory until it is given a program of its own.
 */
int process_create(int parent);
/* undoes process_create() for a process that never got to run */
void process_discard(int id);
/* says which thread runs process @id */
void process_set_thread(int id, int thread_id);
/* the number of the process that the calling thread runs, and its parent's */
int process_self(void);
int process_parent(void);
/* the thread that runs the parent of the calling process, or -1 */
int process_parent_thread(void);

/*
 * A new child borrows its parent's memory until it starts a program of its
 * own, and the parent must not run meanwhile. process_lend_to() notes, for
 * the calling process, which child borrows; process_return_loan() is called
 * by that child when it stops borrowing, and wakes the parent.
 */
void process_lend_to(int child);
void process_return_loan(void);

/*
 * A program that asks for a copy of itself ("fork") cannot have one: there
 * is only one memory. It gets the next best thing. The calling process's
 * memory, and its stack from @stack_pointer up, are saved into the unused
 * space of its new child @child. The child then runs on the parent's
 * memory as any new child does, and when it gives the loan back the saved
 * memory is put back first: the parent finds everything as it left it.
 * Returns 0, or -ENOMEM if the parent's memory does not fit.
 */
int process_save_for(int child, unsigned long stack_pointer);
/*
 * The id of a process that was made by "fork" and has neither started a
 * program nor ended yet, so that its parent still cannot run; 0 if none.
 */
int process_unfinished_fork(void);

/*
 * Ends the calling process: closes its files, wakes its parent, and keeps
 * @status for the parent to collect. The caller must end its thread next.
 */
void process_exit(int status);
/*
 * Ends process @id wherever it is, as the signal numbered @signal does to
 * a program that has not asked to handle it. Its parent collects the
 * status -@signal: a negative status means "killed", not "exited". If the
 * caller ends itself, it must end its thread next. Returns 0, or -ESRCH
 * if there is no such process.
 */
int process_kill(int id, int signal);
/*
 * Collects a child of the calling process that has ended: returns its
 * number and stores its status in *@status. If none has ended yet, sleeps
 * until one does, or returns 0 at once if @wait is false. Returns -ECHILD
 * if the caller has no children.
 */
int process_wait(int *status, bool wait);

/*
 * A process's own space holds its program at the start, then its heap,
 * which grows upwards, and its mapped memory, taken from the end downwards.
 */

/* where the own space of process @id starts, and how large every space is */
void *process_space(int id);
size_t process_space_size(void);
/* fills the own space of process @id with zeroes where it was used */
void process_clear_space(int id);
/* from now on process @id uses its own space; its heap starts at @heap_start */
void process_use_own_space(int id, void *heap_start);

/* the three below act on the calling process */

/*
 * Moves the end of the heap to @wanted, if that lies between its start and
 * the mapped memory. Returns where the heap ends afterwards. This is what
 * the "brk" system call does.
 */
void *process_move_heap_end(void *wanted);
/*
 * Mapped memory: whole pages of zeroes that a program asks for one piece at
 * a time. This is what "mmap" gives out. Returns the start of @size bytes,
 * or NULL if there is no room.
 */
void *process_map_memory(size_t size);
/* takes @size bytes at @start back; this is what "munmap" does */
void process_unmap_memory(void *start, size_t size);

/*
 * Open files. A program names a file it has opened by a small number, a
 * "descriptor". The functions below act on the calling process.
 */

/* how many descriptors one process can have */
#define PROCESS_MOST_OPEN_FILES	64

/* the things a descriptor can stand for */
enum open_kind {
	OPEN_FILE,		/* a file of the box's file system */
	OPEN_TERMINAL,		/* the real terminal */
	OPEN_PIPE_READER,	/* the reading end of a pipe */
	OPEN_PIPE_WRITER,	/* the writing end of a pipe */
	OPEN_PIPE_BOTH,		/* a named pipe opened to read and write */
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
	int		open_flags;	/* opened to read, to write, ... */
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

/*
 * A descriptor can be marked to be closed when its process starts a new
 * program. process_close_marked() closes all that are marked.
 */
void process_mark_close_on_exec(int descriptor, bool marked);
void process_close_marked(void);

