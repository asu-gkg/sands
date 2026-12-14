/*
 * thread.h - the threads that run inside a box
 *
 * A box can hold several threads. Each thread runs one function on its own
 * stack; all of them share the box's memory. They take turns: a thread runs
 * until it calls thread_yield() or finishes, then the next one runs.
 * Committing the box captures all of them together.
 */

#pragma once

#include <stddef.h>

/* the most threads one box can hold at the same time */
#define THREAD_MAX	8

/*
 * For code that runs inside the box.
 */

/* starts a new thread in @function; returns its id, or -1 if the box is full */
int thread_spawn(void (*function)(void));
/*
 * Starts a new thread at the instruction @entry: the start of a program
 * that the loader put in the box. Returns its id, or -1 if the box is full.
 */
int thread_spawn_at(void *entry);
/* pauses the calling thread so that the others can have their turn */
void thread_yield(void);
/* ends the calling thread; returning from its function does the same */
void thread_exit(void);

/*
 * For the box itself. Code inside the box must not call these.
 */

/* how many bytes of the box's memory the threads need for themselves */
size_t thread_area_size(void);
/* tells the threads where that memory is; it must start out as all zeroes */
void thread_area_init(void *memory);
/* gives every thread one turn, then returns */
void thread_run_round(void);
