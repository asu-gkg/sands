/*
 * thread.c - the threads inside a box, and taking turns between them
 *
 * Every thread has its own stack. While a thread is paused its registers
 * are saved on that stack, and the table only notes where the stack ends.
 * Table and stacks are kept in the box's memory, so a copy of that memory
 * captures every thread at once.
 */

#include <stdint.h>
#include <string.h>

#include <sands/thread.h>

#define THREAD_STACK_SIZE	(8UL * 1024 * 1024)

enum thread_state {
	THREAD_UNUSED = 0,	/* this entry of the table is free */
	THREAD_RUNNABLE,		/* this thread wants another turn */
	THREAD_ASLEEP,		/* this thread waits for thread_wake() */
};

/* these two are in switch.S */
void switch_stacks(void **save_stack_pointer, void *load_stack_pointer);
void jump_to_program(void *entry, void *stack_pointer);

struct thread {
	enum thread_state	state;
	void		(*function)(void);	/* for a built-in thread */
	void		*entry;		/* for a loaded program */
	void		*program_stack;	/* its stack when it starts */
	void		*stack_pointer;	/* where its stack ends while paused */
	unsigned long	fs_base;	/* its FS register; 0 if never set */
};

/* what switch_stacks() takes from a stack when it resumes it */
struct paused_stack {
	void		*saved_registers[6];
	void		(*resume_at)(void);
	void		*unused;	/* aligns the stack as a call does */
};

/* everything the threads need; it sits at the start of the box's memory */
struct thread_area {
	int		running_thread;	/* the thread having its turn */
	struct thread	threads[THREAD_MAX];
	char		stacks[THREAD_MAX][THREAD_STACK_SIZE];
};

static struct thread_area *area;
/* where the host's stack ends while a thread runs; not part of the box */
static void *host_stack_pointer;

size_t thread_area_size(void)
{
	return sizeof(struct thread_area);
}

void thread_area_init(void *memory)
{
	area = memory;
}

/* thread_run_round - gives every runnable thread one turn, in table order */
int thread_run_round(void)
{
	struct thread *thread;
	int turn_count = 0;
	int thread_id;

	for (thread_id = 0; thread_id < THREAD_MAX; thread_id++) {
		thread = &area->threads[thread_id];
		if (thread->state != THREAD_RUNNABLE)
			continue;
		area->running_thread = thread_id;
		switch_stacks(&host_stack_pointer, thread->stack_pointer);
		turn_count = turn_count + 1;
	}
	return turn_count;
}

/* thread_yield - pauses the caller on its own stack and resumes the host */
void thread_yield(void)
{
	struct thread *thread = &area->threads[area->running_thread];

	switch_stacks(&thread->stack_pointer, host_stack_pointer);
}

/* thread_exit - frees the caller's table entry and returns to the host */
void thread_exit(void)
{
	struct thread *thread = &area->threads[area->running_thread];

	thread->state = THREAD_UNUSED;
	/* nothing will switch back to this stack, so this does not return */
	switch_stacks(&thread->stack_pointer, host_stack_pointer);
}

/* returns the address just past a thread's stack, as a multiple of 16 */
static uintptr_t stack_top(int thread_id)
{
	uintptr_t top = (uintptr_t)area->stacks[thread_id] + THREAD_STACK_SIZE;

	return top - top % 16;
}

/* where every thread begins: in its program, or in its function */
static void start_thread(void)
{
	struct thread *thread = &area->threads[area->running_thread];

	if (thread->entry != NULL)
		jump_to_program(thread->entry, thread->program_stack);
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

/*
 * Sets up a thread whose first turn begins in start_thread(). The startup
 * words, if any, are what a loaded program reads from its stack.
 */
static int prepare_thread(void (*function)(void), void *entry,
			  const unsigned long *startup_words, size_t word_count)
{
	int thread_id = find_unused_thread();
	struct thread *thread;
	struct paused_stack *paused;
	size_t startup_size = word_count * sizeof(unsigned long);
	uintptr_t startup_block;

	if (thread_id < 0)
		return -1;
	thread = &area->threads[thread_id];
	thread->state = THREAD_RUNNABLE;
	thread->function = function;
	thread->entry = entry;
	thread->fs_base = 0;

	/*
	 * At the top of the stack: the startup words, at an address that is
	 * a multiple of 16 as the processor wants. Below them: a stack that
	 * looks as if it had been paused just before start_thread().
	 */
	startup_block = stack_top(thread_id) - startup_size;
	startup_block = startup_block - startup_block % 16;
	memcpy((void *)startup_block, startup_words, startup_size);
	thread->program_stack = (void *)startup_block;

	paused = (struct paused_stack *)startup_block - 1;
	memset(paused, 0, sizeof(*paused));
	paused->resume_at = start_thread;
	thread->stack_pointer = paused;
	return thread_id;
}

/* thread_spawn - prepares a thread that runs @function */
int thread_spawn(void (*function)(void))
{
	return prepare_thread(function, NULL, NULL, 0);
}

/* thread_spawn_at - prepares a thread that starts at the instruction @entry */
int thread_spawn_at(void *entry, const unsigned long *startup_words,
		    size_t word_count)
{
	return prepare_thread(NULL, entry, startup_words, word_count);
}

/* thread_set_fs_base - records the calling thread's FS register value */
void thread_set_fs_base(unsigned long address)
{
	area->threads[area->running_thread].fs_base = address;
}

/* thread_fs_base - the calling thread's FS register value, or 0 */
unsigned long thread_fs_base(void)
{
	return area->threads[area->running_thread].fs_base;
}

/* thread_self - the id of the calling thread */
int thread_self(void)
{
	return area->running_thread;
}

/* thread_sleep - the caller gets no more turns until it is woken */
void thread_sleep(void)
{
	area->threads[area->running_thread].state = THREAD_ASLEEP;
	thread_yield();
}

/* thread_wake - lets thread @thread_id have turns again */
void thread_wake(int thread_id)
{
	struct thread *thread = &area->threads[thread_id];

	if (thread->state == THREAD_ASLEEP)
		thread->state = THREAD_RUNNABLE;
}
