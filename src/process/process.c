/*
 * process.c - what the box keeps for the program running in it, apart from
 * its threads
 */

#include <string.h>

#include <sands/process.h>

struct process_state {
	char	*heap_start;
	char	*heap_end;	/* the heap is [heap_start, heap_end) */
	char	*heap_limit;	/* heap_end may not pass this */
};

static struct process_state *state;

size_t process_state_size(void)
{
	return sizeof(struct process_state);
}

void process_init(void *state_memory)
{
	state = state_memory;
}

/* process_set_heap - the heap starts empty at @start, may grow to @limit */
void process_set_heap(void *start, void *limit)
{
	state->heap_start = start;
	state->heap_end = start;
	state->heap_limit = limit;
}

/* process_move_heap_end - moves the end of the heap if @wanted is allowed */
void *process_move_heap_end(void *wanted)
{
	char *new_end = wanted;

	if (new_end < state->heap_start || new_end > state->heap_limit)
		return state->heap_end;

	/* memory given back must read as zeroes if the heap grows again */
	if (new_end < state->heap_end)
		memset(new_end, 0, state->heap_end - new_end);
	state->heap_end = new_end;
	return state->heap_end;
}
