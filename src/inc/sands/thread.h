/*
 * thread.h - the threads that run inside a box
 *
 * A box can hold several threads. Each thread runs one function on its own
 * stack; all of them share the box's memory. They take turns: a thread runs
 * until it calls thread_yield() or finishes, then the next one runs.
 * Committing the box captures all of them together.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* the most threads one box can hold at the same time */
#define THREAD_MAX	8

/*
 * For code that runs inside the box.
 */

/* starts a new thread in @function; returns its id, or -1 if the box is full */
int thread_spawn(void (*function)(void));
/*
 * Everything the processor needs to go on with a program at some point:
 * its general registers and the address of its next instruction.
 */
struct thread_registers {
	unsigned long	rax, rbx, rcx, rdx, rsi, rdi, rbp, rsp;
	unsigned long	r8, r9, r10, r11, r12, r13, r14, r15;
	unsigned long	rip;
};

/* starts a new thread that goes on from @registers; its id, or -1 */
int thread_spawn_with(const struct thread_registers *registers);
/*
 * For the calling thread: gives up where it is now; its next turn goes on
 * from @registers instead. Neither returns. After thread_park_with() the
 * thread is also asleep until it is woken.
 */
void thread_restart_with(const struct thread_registers *registers);
void thread_park_with(const struct thread_registers *registers);

/*
 * Starts a new thread at the instruction @entry: the start of a program
 * that the loader put in the box. The @word_count words at @startup_words
 * are placed at the top of its stack, where a starting program looks for
 * them. Returns its id, or -1 if the box is full.
 */
int thread_spawn_at(void *entry, const unsigned long *startup_words,
		    size_t word_count);

/*
 * A program built with the C library points the processor's FS register at
 * its own private data. Each thread has its own value for it. These two
 * record and read the calling thread's value; 0 means it has not set one.
 */
void thread_set_fs_base(unsigned long address);
unsigned long thread_fs_base(void);
/* the same for another thread, which has not run yet */
void thread_set_fs_base_of(int thread_id, unsigned long address);

/*
 * For the calling thread: gives up where it is and starts over at the
 * instruction @entry, with the startup words at the top of its stack, as
 * thread_spawn_at() does for a new thread. Does not return.
 */
void thread_restart_at(void *entry, const unsigned long *startup_words,
		       size_t word_count);
/* pauses the calling thread so that the others can have their turn */
void thread_yield(void);
/*
 * The same, for a thread that looked for something, did not find it, and
 * can do nothing until some other thread brings it.
 */
void thread_yield_waiting(void);
/* ends the calling thread; returning from its function does the same */
void thread_exit(void);

/*
 * Ends another thread, which is paused: it gets no more turns. A thread
 * that ends itself this way must call thread_exit() right after.
 */
void thread_end(int thread_id);

/*
 * If @address lies in the stack of some thread, returns the address just
 * past that stack; otherwise 0.
 */
unsigned long thread_stack_end(unsigned long address);

/* the id of the calling thread */
int thread_self(void);
/*
 * Puts the calling thread to sleep: it gets no more turns until another
 * thread calls thread_wake() with its id. A thread that waits for something
 * checks for it, sleeps if it is not there yet, and checks again on waking.
 */
void thread_sleep(void);
/* lets thread @thread_id have turns again; harmless if it is not asleep */
void thread_wake(int thread_id);

/*
 * For the box itself. Code inside the box must not call these.
 */

/* how many bytes of the box's memory the threads need for themselves */
size_t thread_area_size(void);
/* tells the threads where that memory is; it must start out as all zeroes */
void thread_area_init(void *memory);
/* gives every thread one turn; returns how many threads had one */
int thread_run_round(void);
/*
 * True if threads remain but the last round got none of them any further:
 * each one is asleep or used its turn only for thread_yield_waiting().
 * Nothing inside the box can change that any more.
 */
bool thread_round_was_idle(void);
