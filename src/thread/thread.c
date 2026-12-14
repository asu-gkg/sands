/*
 * thread.c - the threads inside a box, and taking turns between them
 *
 * Every thread has its own registers and its own stack. Both are kept in the
 * box's memory, so a copy of that memory captures every thread at once.
 */

#include <ucontext.h>

#include <sands/thread.h>

#define THREAD_STACK_SIZE	(64 * 1024)

enum thread_state {
	THREAD_UNUSED = 0,	/* this entry of the table is free */
	THREAD_RUNNABLE,		/* this thread wants another turn */
};

struct thread {
	enum thread_state	state;
	void		(*function)(void);
	ucontext_t	registers;	/* saved while the thread is paused */
};

/* everything the threads need; it sits at the start of the box's memory */
struct thread_area {
	int		running_thread;	/* the thread having its turn */
	struct thread	threads[THREAD_MAX];
	char		stacks[THREAD_MAX][THREAD_STACK_SIZE];
};

static struct thread_area *area;
/* the host's registers while a thread runs; these are not part of the box */
static ucontext_t host_registers;

size_t thread_area_size(void)
{
	return sizeof(struct thread_area);
}

void thread_area_init(void *memory)
{
	area = memory;
}

/* thread_run_round - gives every runnable thread one turn, in table order */
void thread_run_round(void)
{
	struct thread *thread;
	int thread_id;

	for (thread_id = 0; thread_id < THREAD_MAX; thread_id++) {
		thread = &area->threads[thread_id];
		if (thread->state != THREAD_RUNNABLE)
			continue;
		area->running_thread = thread_id;
		swapcontext(&host_registers, &thread->registers);
	}
}

/* thread_yield - saves the caller's registers and returns to the host */
void thread_yield(void)
{
	struct thread *thread = &area->threads[area->running_thread];

	swapcontext(&thread->registers, &host_registers);
}

/* thread_exit - frees the caller's table entry and returns to the host */
void thread_exit(void)
{
	area->threads[area->running_thread].state = THREAD_UNUSED;
	setcontext(&host_registers);
}

/* where every thread begins: runs its function, then ends the thread */
static void start_thread(void)
{
	struct thread *thread = &area->threads[area->running_thread];

	thread->function();
	thread_exit();
}

/* returns the id of a table entry that no thread is using, or -1 */
static int find_unused_thread(void)
{
	int thread_id;

	for (thread_id = 0; thread_id < THREAD_MAX; thread_id++) {
		if (area->threads[thread_id].state == THREAD_UNUSED)
			return thread_id;
	}
	return -1;
}

/* thread_spawn - prepares a thread that starts @function on its first turn */
int thread_spawn(void (*function)(void))
{
	struct thread *thread;
	int thread_id = find_unused_thread();

	if (thread_id < 0)
		return -1;

	thread = &area->threads[thread_id];
	thread->state = THREAD_RUNNABLE;
	thread->function = function;

	/* point the thread's registers at its own stack and at start_thread */
	getcontext(&thread->registers);
	thread->registers.uc_stack.ss_sp = area->stacks[thread_id];
	thread->registers.uc_stack.ss_size = THREAD_STACK_SIZE;
	makecontext(&thread->registers, start_thread, 0);
	return thread_id;
}
