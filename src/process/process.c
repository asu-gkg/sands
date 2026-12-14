/*
 * process.c - what the box keeps for the program running in it, apart from
 * its threads
 */

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include <sands/fs.h>
#include <sands/memory.h>
#include <sands/pipe.h>
#include <sands/process.h>

struct process_state {
	char	*heap_start;
	char	*heap_end;	/* the heap is [heap_start, heap_end) */
	char	*mapped_start;	/* mapped memory starts here ... */
	char	*space_limit;	/* ... and ends here */
	struct open_file open_files[PROCESS_MOST_OPEN_FILES];
	/* for each descriptor: which open file it stands for, plus 1; or 0 */
	int	descriptors[PROCESS_MOST_OPEN_FILES];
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
	for (descriptor = 0; descriptor <= 2; descriptor++)
		process_open(OPEN_TERMINAL, descriptor, false);
}

/* process_set_heap - the heap starts empty at @start, may grow to @limit */
void process_set_heap(void *start, void *limit)
{
	state->heap_start = start;
	state->heap_end = start;
	state->mapped_start = limit;
	state->space_limit = limit;
}

/* process_move_heap_end - moves the end of the heap if @wanted is allowed */
void *process_move_heap_end(void *wanted)
{
	char *new_end = wanted;

	if (new_end < state->heap_start || new_end > state->mapped_start)
		return state->heap_end;

	/* memory given back must read as zeroes if the heap grows again */
	if (new_end < state->heap_end)
		memset(new_end, 0, state->heap_end - new_end);
	state->heap_end = new_end;
	return state->heap_end;
}

/* returns the lowest descriptor from @lowest up that is not open */
static int find_free_descriptor_from(int lowest)
{
	int descriptor;

	for (descriptor = lowest; descriptor < PROCESS_MOST_OPEN_FILES;
	     descriptor++) {
		if (state->descriptors[descriptor] == 0)
			return descriptor;
	}
	return -EMFILE;		/* "too many open files" */
}

static int find_free_descriptor(void)
{
	return find_free_descriptor_from(0);
}

/* process_open - opens something new under the lowest free descriptor */
int process_open(enum open_kind kind, int number, bool appends)
{
	struct open_file *file;
	int descriptor = find_free_descriptor();
	int index;

	if (descriptor < 0)
		return descriptor;
	for (index = 0; index < PROCESS_MOST_OPEN_FILES; index++) {
		file = &state->open_files[index];
		if (file->holder_count > 0)
			continue;
		file->holder_count = 1;
		file->kind = kind;
		file->appends = appends;
		file->open_flags = O_RDWR;
		file->number = number;
		file->position = 0;
		state->descriptors[descriptor] = index + 1;
		return descriptor;
	}
	return -EMFILE;
}

/* process_open_file - the open file behind @descriptor, or NULL */
struct open_file *process_open_file(int descriptor)
{
	if (descriptor < 0 || descriptor >= PROCESS_MOST_OPEN_FILES)
		return NULL;
	if (state->descriptors[descriptor] == 0)
		return NULL;
	return &state->open_files[state->descriptors[descriptor] - 1];
}

/* process_close - closes @descriptor */
int process_close(int descriptor)
{
	struct open_file *file = process_open_file(descriptor);

	if (file == NULL)
		return -EBADF;		/* "that is not an open file" */
	state->descriptors[descriptor] = 0;
	file->holder_count = file->holder_count - 1;
	if (file->holder_count > 0)
		return 0;

	/* that was its last descriptor: a pipe must know its end is gone */
	if (file->kind == OPEN_PIPE_READER)
		pipe_drop_reader(file->number);
	if (file->kind == OPEN_PIPE_WRITER)
		pipe_drop_writer(file->number);
	return 0;
}

/* process_duplicate - makes a second descriptor for an open file */
int process_duplicate(int descriptor, int wanted)
{
	struct open_file *file = process_open_file(descriptor);

	if (file == NULL)
		return -EBADF;
	if (wanted == descriptor)
		return wanted;
	if (wanted < 0)
		wanted = find_free_descriptor();
	if (wanted < 0 || wanted >= PROCESS_MOST_OPEN_FILES)
		return -EMFILE;

	process_close(wanted);	/* fine if it was not open */
	state->descriptors[wanted] = state->descriptors[descriptor];
	file->holder_count = file->holder_count + 1;
	return wanted;
}

int process_current_directory(void)
{
	return state->current_directory;
}

void process_set_current_directory(int number)
{
	state->current_directory = number;
}

/* returns @size made larger, if need be, to fill whole pages */
static size_t in_whole_pages(size_t size)
{
	size_t page_count = size / MEMORY_PAGE_SIZE;

	if (size % MEMORY_PAGE_SIZE != 0)
		page_count = page_count + 1;
	return page_count * MEMORY_PAGE_SIZE;
}

/* process_map_memory - takes pages of zeroes from just below the last piece */
void *process_map_memory(size_t size)
{
	size = in_whole_pages(size);
	if (size > (size_t)(state->mapped_start - state->heap_end))
		return NULL;
	state->mapped_start = state->mapped_start - size;
	return state->mapped_start;
}

/* process_unmap_memory - takes a piece of mapped memory back */
void process_unmap_memory(void *start, size_t size)
{
	char *piece = start;

	size = in_whole_pages(size);
	/* whoever gets this memory next must find zeroes in it */
	memset(piece, 0, size);
	/* only the lowest piece can be handed out again; others stay unused */
	if (piece == state->mapped_start)
		state->mapped_start = state->mapped_start + size;
}

/* process_duplicate_from - a second descriptor, numbered @lowest or higher */
int process_duplicate_from(int descriptor, int lowest)
{
	int wanted = find_free_descriptor_from(lowest);

	if (wanted < 0)
		return wanted;
	return process_duplicate(descriptor, wanted);
}

/* process_clear_memory - wipes what the last program left behind */
void process_clear_memory(void *space_start)
{
	char *start = space_start;

	if (state->space_limit == NULL)
		return;		/* no program has been loaded yet */
	memset(start, 0, state->heap_end - start);
	memset(state->mapped_start, 0,
	       state->space_limit - state->mapped_start);
}
