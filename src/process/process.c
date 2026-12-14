/*
 * process.c - what the box keeps for the program running in it, apart from
 * its threads
 */

#include <errno.h>
#include <string.h>

#include <sands/fs.h>
#include <sands/process.h>

struct process_state {
	char	*heap_start;
	char	*heap_end;	/* the heap is [heap_start, heap_end) */
	char	*heap_limit;	/* heap_end may not pass this */
	struct open_file open_files[PROCESS_MOST_OPEN_FILES];
	int	current_directory;	/* where relative paths start from */
};

static struct process_state *state;

size_t process_state_size(void)
{
	return sizeof(struct process_state);
}

void process_init(void *state_memory)
{
	int descriptor;

	state = state_memory;
	state->current_directory = FS_TOP;
	/* a program starts with the terminal open as descriptors 0, 1, 2 */
	for (descriptor = 0; descriptor <= 2; descriptor++) {
		state->open_files[descriptor].in_use = true;
		state->open_files[descriptor].is_terminal = true;
	}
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

/* process_open - opens file @number under the lowest free descriptor */
int process_open(int number, bool appends)
{
	struct open_file *file;
	int descriptor;

	for (descriptor = 0; descriptor < PROCESS_MOST_OPEN_FILES;
	     descriptor++) {
		file = &state->open_files[descriptor];
		if (file->in_use)
			continue;
		memset(file, 0, sizeof(*file));
		file->in_use = true;
		file->appends = appends;
		file->number = number;
		return descriptor;
	}
	return -EMFILE;		/* "too many open files" */
}

/* process_open_file - the open file behind @descriptor, or NULL */
struct open_file *process_open_file(int descriptor)
{
	if (descriptor < 0 || descriptor >= PROCESS_MOST_OPEN_FILES)
		return NULL;
	if (!state->open_files[descriptor].in_use)
		return NULL;
	return &state->open_files[descriptor];
}

/* process_close - closes @descriptor */
int process_close(int descriptor)
{
	struct open_file *file = process_open_file(descriptor);

	if (file == NULL)
		return -EBADF;		/* "that is not an open file" */
	file->in_use = false;
	return 0;
}

int process_current_directory(void)
{
	return state->current_directory;
}

void process_set_current_directory(int number)
{
	state->current_directory = number;
}
