/*
 * thread.c - the threads inside a box, and taking turns between them
 *
 * Every thread has its own stack. While a thread is paused its registers
 * are saved on that stack, and the table only notes where the stack ends.
 * Table and stacks are kept in the box's memory, so a copy of that memory
 * captures every thread at once.
 */

#include <stdbool.h>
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
void switch_to_registers(void **save_stack_pointer,
			 const struct thread_registers *registers,
			 unsigned long fs_base);

struct thread {
	enum thread_state	state;
	void		(*function)(void);	/* for a built-in thread */
	void		*stack_pointer;	/* where its stack ends while paused */
	/* if set, its next turn goes on from these instead of its stack */
	bool		has_registers;
	struct thread_registers	registers;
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
/* for thread_round_was_idle(); the host's own notes, not part of the box */
static bool turn_only_waited;
static bool round_got_further;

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

	round_got_further = false;
	for (thread_id = 0; thread_id < THREAD_MAX; thread_id++) {
		thread = &area->threads[thread_id];
		if (thread->state != THREAD_RUNNABLE)
			continue;
		area->running_thread = thread_id;
		turn_only_waited = false;
		if (thread->has_registers) {
			thread->has_registers = false;
			switch_to_registers(&host_stack_pointer,
					    &thread->registers,
					    thread->fs_base);
		} else {
			switch_stacks(&host_stack_pointer,
				      thread->stack_pointer);
		}
		turn_count = turn_count + 1;
		if (!turn_only_waited)
			round_got_further = true;
	}
	return turn_count;
}

/* thread_round_was_idle - threads remain, but the last round moved none */
bool thread_round_was_idle(void)
{
	int thread_id;

	if (round_got_further)
		return false;
	for (thread_id = 0; thread_id < THREAD_MAX; thread_id++) {
		if (area->threads[thread_id].state != THREAD_UNUSED)
			return true;
	}
	return false;
}

/* thread_yield_waiting - a yield by a thread that found nothing to do */
void thread_yield_waiting(void)
{
	turn_only_waited = true;
	thread_yield();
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

	thread->function();
	thread_exit();
}

/* thread_end - thread @thread_id, paused wherever it is, never runs again */
void thread_end(int thread_id)
{
	area->threads[thread_id].state = THREAD_UNUSED;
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

/* claims an unused table entry; returns its id, or -1 */
static int claim_thread(void)
{
	int thread_id = find_unused_thread();

	if (thread_id < 0)
		return -1;
	memset(&area->threads[thread_id], 0, sizeof(struct thread));
	area->threads[thread_id].state = THREAD_RUNNABLE;
	return thread_id;
}

/* thread_spawn - prepares a thread that runs @function */
int thread_spawn(void (*function)(void))
{
	int thread_id = claim_thread();
	struct paused_stack *paused;

	if (thread_id < 0)
		return -1;
	area->threads[thread_id].function = function;

	/* a stack that looks as if it had been paused before start_thread() */
	paused = (struct paused_stack *)stack_top(thread_id) - 1;
	memset(paused, 0, sizeof(*paused));
	paused->resume_at = start_thread;
	area->threads[thread_id].stack_pointer = paused;
	return thread_id;
}

/* thread_spawn_with - prepares a thread that goes on from @registers */
int thread_spawn_with(const struct thread_registers *registers)
{
	int thread_id = claim_thread();

	if (thread_id < 0)
		return -1;
	area->threads[thread_id].registers = *registers;
	area->threads[thread_id].has_registers = true;
	return thread_id;
}

/*
 * Puts the startup words at the top of a thread's stack, at an address that
 * is a multiple of 16 as the processor wants, and returns that address: a
 * starting program has its stack pointer there.
 */
static unsigned long place_startup_words(int thread_id,
					 const unsigned long *startup_words,
					 size_t word_count)
{
	size_t startup_size = word_count * sizeof(unsigned long);
	uintptr_t startup_block = stack_top(thread_id) - startup_size;

	startup_block = startup_block - startup_block % 16;
	memcpy((void *)startup_block, startup_words, startup_size);
	return startup_block;
}

/* thread_spawn_at - prepares a thread that starts at the instruction @entry */
int thread_spawn_at(void *entry, const unsigned long *startup_words,
		    size_t word_count)
{
	struct thread_registers registers = { .rip = (unsigned long)entry };
	int thread_id = thread_spawn_with(&registers);

	if (thread_id < 0)
		return -1;
	area->threads[thread_id].registers.rsp =
		place_startup_words(thread_id, startup_words, word_count);
	return thread_id;
}

/* leaves the calling thread for the host, never to come back to this point */
static void leave_for_good(struct thread *thread)
{
	switch_stacks(&thread->stack_pointer, host_stack_pointer);
}

/* thread_restart_with - the caller's next turn goes on from @registers */
void thread_restart_with(const struct thread_registers *registers)
{
	struct thread *thread = &area->threads[area->running_thread];

	thread->registers = *registers;
	thread->has_registers = true;
	leave_for_good(thread);
}

/* thread_park_with - the same, and the caller sleeps until it is woken */
void thread_park_with(const struct thread_registers *registers)
{
	struct thread *thread = &area->threads[area->running_thread];

	thread->state = THREAD_ASLEEP;
	thread_restart_with(registers);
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

/* thread_set_fs_base_of - sets the FS value another thread will start with */
void thread_set_fs_base_of(int thread_id, unsigned long address)
{
	area->threads[thread_id].fs_base = address;
}

/* thread_restart_at - the caller starts over at @entry with a fresh stack */
void thread_restart_at(void *entry, const unsigned long *startup_words,
		       size_t word_count)
{
	struct thread_registers registers = { .rip = (unsigned long)entry };

	registers.rsp = place_startup_words(area->running_thread,
					    startup_words, word_count);
	thread_restart_with(&registers);
}

/* thread_stack_end - the end of the thread stack that holds @address, or 0 */
unsigned long thread_stack_end(unsigned long address)
{
	unsigned long start, end;
	int thread_id;

	for (thread_id = 0; thread_id < THREAD_MAX; thread_id++) {
		start = (unsigned long)area->stacks[thread_id];
		end = start + THREAD_STACK_SIZE;
		if (address >= start && address < end)
			return end;
	}
	return 0;
}
