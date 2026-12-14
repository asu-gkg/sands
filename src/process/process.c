/*
 * process.c - the programs running in the box
 */

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include <sands/fs.h>
#include <sands/memory.h>
#include <sands/pipe.h>
#include <sands/process.h>
#include <sands/thread.h>

/* open files are shared by all processes: a child inherits its parent's */
#define OPEN_FILE_COUNT	128

/*
 * A piece of mapped memory that its program gave back. The note about it
 * is kept in the piece itself, at its start; the rest of it is zeroes.
 */
struct free_piece {
	size_t			size;
	struct free_piece	*next;
};

struct process {
	bool	in_use;
	bool	has_ended;	/* it waits for its parent to collect it */
	int	status;		/* what it ended with */
	int	parent;		/* the process that started it, or 0 */
	int	thread;		/* the thread that runs it */
	int	borrower;	/* a child using its memory just now, or 0 */

	/*
	 * If this process was made by "fork": what it must put back into
	 * its parent's memory when it stops borrowing it. The saved bytes
	 * lie one after another at the start of this process's own space.
	 */
	bool	holds_saved_memory;
	char	*saved_low, *saved_high, *saved_stack;	/* where each goes */
	size_t	saved_low_size, saved_high_size, saved_stack_size;

	/* its memory: its own space, or its parent's while it borrows that */
	char	*heap_start;
	char	*heap_end;	/* the heap is [heap_start, heap_end) */
	char	*mapped_start;	/* mapped memory starts here ... */
	/* pieces of mapped memory that were given back, to hand out again */
	struct free_piece	*free_pieces;
	char	*space_limit;	/* ... and ends here */

	/* for each descriptor: which open file it stands for, plus 1; or 0 */
	int	descriptors[PROCESS_MOST_OPEN_FILES];
	bool	close_on_exec[PROCESS_MOST_OPEN_FILES];
	int	current_directory;	/* where relative paths start from */
};

struct process_state {
	struct process		processes[PROCESS_MAX];
	struct open_file	open_files[OPEN_FILE_COUNT];
	/* for each thread: the number of the process it runs, or 0 */
	int			process_of_thread[THREAD_MAX];
	char			*spaces;	/* where the spaces begin */
	size_t			space_size;
	/*
	 * How far each space has been used, from its start upwards and
	 * from its end downwards, by whatever ran in it; NULL if not at
	 * all. The next program to be loaded there needs zeroes.
	 */
	char			*used_up_to[PROCESS_MAX];
	char			*used_down_to[PROCESS_MAX];
};

static struct process_state *state;

size_t process_state_size(void)
{
	return sizeof(struct process_state);
}

void process_init(void *state_memory, void *spaces, size_t space_size)
{
	state = state_memory;
	state->spaces = spaces;
	state->space_size = space_size;
}

/* processes are numbered from 1, so that 0 can mean "none" */
static struct process *process_number(int id)
{
	return &state->processes[id - 1];
}

/* the process that the calling thread runs */
static struct process *self(void)
{
	return process_number(process_self());
}

int process_self(void)
{
	return state->process_of_thread[thread_self()];
}

int process_parent(void)
{
	return self()->parent;
}

int process_parent_thread(void)
{
	if (self()->parent == 0)
		return -1;
	return process_number(self()->parent)->thread;
}

void process_set_thread(int id, int thread_id)
{
	process_number(id)->thread = thread_id;
	state->process_of_thread[thread_id] = id;
}

/* returns the lowest descriptor of @process from @lowest up that is free */
static int find_free_descriptor(struct process *process, int lowest)
{
	int descriptor;

	for (descriptor = lowest; descriptor < PROCESS_MOST_OPEN_FILES;
	     descriptor++) {
		if (process->descriptors[descriptor] == 0)
			return descriptor;
	}
	return -EMFILE;		/* "too many open files" */
}

/* opens something new for @process under its lowest free descriptor */
static int open_for(struct process *process, enum open_kind kind, int number,
		    bool appends)
{
	struct open_file *file;
	int descriptor = find_free_descriptor(process, 0);
	int index;

	if (descriptor < 0)
		return descriptor;
	for (index = 0; index < OPEN_FILE_COUNT; index++) {
		file = &state->open_files[index];
		if (file->holder_count > 0)
			continue;
		file->holder_count = 1;
		file->kind = kind;
		file->appends = appends;
		file->open_flags = O_RDWR;
		file->number = number;
		file->position = 0;
		process->descriptors[descriptor] = index + 1;
		process->close_on_exec[descriptor] = false;
		return descriptor;
	}
	return -ENFILE;		/* "too many open files in the system" */
}

/* the open file behind @descriptor of @process, or NULL */
static struct open_file *open_file_of(struct process *process, int descriptor)
{
	if (descriptor < 0 || descriptor >= PROCESS_MOST_OPEN_FILES)
		return NULL;
	if (process->descriptors[descriptor] == 0)
		return NULL;
	return &state->open_files[process->descriptors[descriptor] - 1];
}

/* closes @descriptor of @process */
static int close_for(struct process *process, int descriptor)
{
	struct open_file *file = open_file_of(process, descriptor);

	if (file == NULL)
		return -EBADF;		/* "that is not an open file" */
	process->descriptors[descriptor] = 0;
	file->holder_count = file->holder_count - 1;
	if (file->holder_count > 0)
		return 0;

	/* that was its last descriptor: a pipe must know its end is gone */
	if (file->kind == OPEN_PIPE_READER || file->kind == OPEN_PIPE_BOTH)
		pipe_drop_reader(file->number);
	if (file->kind == OPEN_PIPE_WRITER || file->kind == OPEN_PIPE_BOTH)
		pipe_drop_writer(file->number);
	return 0;
}

/* gives @child a descriptor for everything @parent has open */
static void inherit_files(struct process *child, const struct process *parent)
{
	int descriptor;

	for (descriptor = 0; descriptor < PROCESS_MOST_OPEN_FILES;
	     descriptor++) {
		if (parent->descriptors[descriptor] == 0)
			continue;
		child->descriptors[descriptor] =
			parent->descriptors[descriptor];
		child->close_on_exec[descriptor] =
			parent->close_on_exec[descriptor];
		open_file_of(child, descriptor)->holder_count += 1;
	}
}

/* process_create - makes a new process, a child of @parent unless that is 0 */
int process_create(int parent)
{
	struct process *process;
	int id, descriptor;

	for (id = 1; id <= PROCESS_MAX; id++) {
		if (!process_number(id)->in_use)
			break;
	}
	if (id > PROCESS_MAX)
		return -EAGAIN;		/* "try again later": too many */

	process = process_number(id);
	memset(process, 0, sizeof(*process));
	process->in_use = true;
	process->parent = parent;
	process->current_directory = FS_TOP;
	if (parent == 0) {
		/* the terminal, as descriptors 0, 1 and 2 */
		for (descriptor = 0; descriptor <= 2; descriptor++)
			open_for(process, OPEN_TERMINAL, descriptor, false);
		return id;
	}

	/* a child: the parent's files and directory, and for now its memory */
	inherit_files(process, process_number(parent));
	process->current_directory = process_number(parent)->current_directory;
	process->heap_start = process_number(parent)->heap_start;
	process->heap_end = process_number(parent)->heap_end;
	process->mapped_start = process_number(parent)->mapped_start;
	process->free_pieces = process_number(parent)->free_pieces;
	process->space_limit = process_number(parent)->space_limit;
	return id;
}

/* remembers how much of its own space process @id has used, if it has one */
static void note_space_use(int id)
{
	struct process *process = process_number(id);
	char *space_end = (char *)process_space(id) + state->space_size;

	if (process->space_limit != space_end)
		return;		/* it borrows its parent's memory */
	state->used_up_to[id - 1] = process->heap_end;
	state->used_down_to[id - 1] = process->mapped_start;
}

/* closes everything @process has open */
static void close_all(struct process *process)
{
	int descriptor;

	for (descriptor = 0; descriptor < PROCESS_MOST_OPEN_FILES;
	     descriptor++)
		close_for(process, descriptor);
}

/* process_discard - undoes process_create() */
void process_discard(int id)
{
	close_all(process_number(id));
	process_number(id)->in_use = false;
}

static void return_loan_of(int id);

/* the children of process @id lose their parent: nobody will collect them */
static void release_children_of(int id)
{
	struct process *child;
	int child_id;

	for (child_id = 1; child_id <= PROCESS_MAX; child_id++) {
		child = process_number(child_id);
		if (!child->in_use || child->parent != id)
			continue;
		child->parent = 0;
		if (child->has_ended)
			child->in_use = false;
	}
}

/* ends process @id; @status is what its parent will collect */
static void end_process(int id, int status)
{
	struct process *process = process_number(id);

	note_space_use(id);
	close_all(process);
	release_children_of(id);

	if (process->parent == 0) {
		/* nobody will collect it, so it goes at once */
		process->in_use = false;
		return;
	}
	process->has_ended = true;
	process->status = status;
	return_loan_of(id);
	/* a parent that lends to another child must not be woken by this */
	if (process_number(process->parent)->borrower == 0)
		thread_wake(process_number(process->parent)->thread);
}

/* process_kill - ends process @id from outside, as signal @signal does */
int process_kill(int id, int signal)
{
	struct process *process;

	if (id < 1 || id > PROCESS_MAX)
		return -ESRCH;		/* "no such process" */
	process = process_number(id);
	if (!process->in_use || process->has_ended)
		return -ESRCH;
	/* a child that runs on this process's memory cannot outlive it */
	if (process->borrower != 0)
		process_kill(process->borrower, signal);
	thread_end(process->thread);
	end_process(id, -signal);
	return 0;
}

/* process_exit - ends the calling process */
void process_exit(int status)
{
	end_process(process_self(), status);
}

/* process_unfinished_fork - a fork child that still uses its parent's memory */
int process_unfinished_fork(void)
{
	struct process *process;
	int id;

	for (id = 1; id <= PROCESS_MAX; id++) {
		process = process_number(id);
		if (process->in_use && !process->has_ended &&
		    process->holds_saved_memory)
			return id;
	}
	return 0;
}

void process_lend_to(int child)
{
	self()->borrower = child;
}

/* process_save_for - saves the caller's memory into @child's own space */
int process_save_for(int child_id, unsigned long stack_pointer)
{
	struct process *parent = self();
	struct process *child = process_number(child_id);
	char *space_start = parent->space_limit - state->space_size;
	char *save = process_space(child_id);
	unsigned long stack_end = thread_stack_end(stack_pointer);

	/* the parent's space is used at its low end and at its high end */
	child->saved_low = space_start;
	child->saved_low_size = parent->heap_end - space_start;
	child->saved_high = parent->mapped_start;
	child->saved_high_size = parent->space_limit - parent->mapped_start;
	/* its stack, including the few bytes below the stack pointer */
	child->saved_stack = (char *)stack_pointer - 128;
	child->saved_stack_size = 0;
	if (stack_end != 0)
		child->saved_stack_size = stack_end - stack_pointer + 128;

	if (child->saved_low_size + child->saved_high_size +
	    child->saved_stack_size > state->space_size)
		return -ENOMEM;		/* "out of memory" */

	/* wipe what an earlier process left in the child's space first */
	process_clear_space(child_id);

	memcpy(save, child->saved_low, child->saved_low_size);
	save = save + child->saved_low_size;
	memcpy(save, child->saved_high, child->saved_high_size);
	save = save + child->saved_high_size;
	memcpy(save, child->saved_stack, child->saved_stack_size);
	save = save + child->saved_stack_size;

	/* remember that the child's space now needs wiping before reuse */
	state->used_up_to[child_id - 1] = save;
	state->used_down_to[child_id - 1] =
		(char *)process_space(child_id) + state->space_size;
	child->holds_saved_memory = true;
	return 0;
}

/* puts back what process_save_for() saved, undoing what the child did */
static void restore_parent_memory(struct process *child, int child_id)
{
	struct process *parent = process_number(child->parent);
	char *save = process_space(child_id);

	/* memory the child took beyond what the parent had goes back to zero */
	if (child->heap_end > parent->heap_end)
		memset(parent->heap_end, 0, child->heap_end - parent->heap_end);
	if (child->mapped_start < parent->mapped_start)
		memset(child->mapped_start, 0,
		       parent->mapped_start - child->mapped_start);

	memcpy(child->saved_low, save, child->saved_low_size);
	save = save + child->saved_low_size;
	memcpy(child->saved_high, save, child->saved_high_size);
	save = save + child->saved_high_size;
	memcpy(child->saved_stack, save, child->saved_stack_size);
	child->holds_saved_memory = false;
}

/* process @id no longer uses its parent's memory, if it did */
static void return_loan_of(int id)
{
	struct process *process = process_number(id);
	struct process *parent;

	if (process->parent == 0)
		return;
	parent = process_number(process->parent);
	if (parent->borrower != id)
		return;
	if (process->holds_saved_memory)
		restore_parent_memory(process, id);
	parent->borrower = 0;
	thread_wake(parent->thread);
}

/* process_return_loan - the caller no longer uses its parent's memory */
void process_return_loan(void)
{
	return_loan_of(process_self());
}

/* process_wait - collects a child of the calling process that has ended */
int process_wait(int *status, bool wait)
{
	struct process *child;
	bool has_children;
	int me = process_self();
	int id;

	for (;;) {
		has_children = false;
		for (id = 1; id <= PROCESS_MAX; id++) {
			child = process_number(id);
			if (!child->in_use || child->parent != me)
				continue;
			has_children = true;
			if (!child->has_ended)
				continue;
			*status = child->status;
			child->in_use = false;
			return id;
		}
		if (!has_children)
			return -ECHILD;		/* "no child processes" */
		if (!wait)
			return 0;
		thread_sleep();		/* a child that ends wakes us */
	}
}

/* process_space - where the own space of process @id starts */
void *process_space(int id)
{
	return state->spaces + (id - 1) * state->space_size;
}

size_t process_space_size(void)
{
	return state->space_size;
}

/* process_clear_space - wipes what an earlier program left in a space */
void process_clear_space(int id)
{
	char *space = process_space(id);
	char *space_end = space + state->space_size;

	note_space_use(id);	/* in case @id itself is still using it */
	if (state->used_up_to[id - 1] == NULL)
		return;
	memset(space, 0, state->used_up_to[id - 1] - space);
	memset(state->used_down_to[id - 1], 0,
	       space_end - state->used_down_to[id - 1]);
	state->used_up_to[id - 1] = NULL;
	state->used_down_to[id - 1] = NULL;
}

/* process_use_own_space - process @id moves into its own, fresh space */
void process_use_own_space(int id, void *heap_start)
{
	struct process *process = process_number(id);

	process->heap_start = heap_start;
	process->heap_end = heap_start;
	process->space_limit = (char *)process_space(id) + state->space_size;
	process->mapped_start = process->space_limit;
	process->free_pieces = NULL;
}

/* process_move_heap_end - moves the end of the heap if @wanted is allowed */
void *process_move_heap_end(void *wanted)
{
	struct process *process = self();
	char *new_end = wanted;

	if (new_end < process->heap_start || new_end > process->mapped_start)
		return process->heap_end;

	/* memory given back must read as zeroes if the heap grows again */
	if (new_end < process->heap_end)
		memset(new_end, 0, process->heap_end - new_end);
	process->heap_end = new_end;
	return process->heap_end;
}

/* returns @size made larger, if need be, to fill whole pages */
static size_t in_whole_pages(size_t size)
{
	size_t page_count = size / MEMORY_PAGE_SIZE;

	if (size % MEMORY_PAGE_SIZE != 0)
		page_count = page_count + 1;
	return page_count * MEMORY_PAGE_SIZE;
}

/* takes @size bytes out of a piece that was given back; NULL if none fits */
static void *reuse_free_piece(struct process *process, size_t size)
{
	struct free_piece *previous = NULL;
	struct free_piece *piece;

	for (piece = process->free_pieces; piece != NULL; piece = piece->next) {
		if (piece->size > size) {
			/* its end is handed out; the note at its start stays */
			piece->size = piece->size - size;
			return (char *)piece + piece->size;
		}
		if (piece->size == size)
			break;
		previous = piece;
	}
	if (piece == NULL)
		return NULL;
	/* the whole piece goes: take it off the list and wipe its note */
	if (previous == NULL)
		process->free_pieces = piece->next;
	else
		previous->next = piece->next;
	memset(piece, 0, sizeof(*piece));
	return piece;
}

/* process_map_memory - pages of zeroes: a returned piece, or new ones */
void *process_map_memory(size_t size)
{
	struct process *process = self();
	void *reused;

	size = in_whole_pages(size);
	reused = reuse_free_piece(process, size);
	if (reused != NULL)
		return reused;
	if (size > (size_t)(process->mapped_start - process->heap_end))
		return NULL;
	process->mapped_start = process->mapped_start - size;
	return process->mapped_start;
}

/* process_unmap_memory - takes a piece of mapped memory back */
void process_unmap_memory(void *start, size_t size)
{
	struct process *process = self();
	char *piece = start;
	struct free_piece *note;

	size = in_whole_pages(size);
	/* whoever gets this memory next must find zeroes in it */
	memset(piece, 0, size);
	if (piece == process->mapped_start) {
		/* the lowest piece: the edge of mapped memory moves back */
		process->mapped_start = process->mapped_start + size;
		return;
	}
	note = (struct free_piece *)piece;
	note->size = size;
	note->next = process->free_pieces;
	process->free_pieces = note;
}

int process_open(enum open_kind kind, int number, bool appends)
{
	return open_for(self(), kind, number, appends);
}

struct open_file *process_open_file(int descriptor)
{
	return open_file_of(self(), descriptor);
}

int process_close(int descriptor)
{
	return close_for(self(), descriptor);
}

/* process_duplicate - makes a second descriptor for an open file */
int process_duplicate(int descriptor, int wanted)
{
	struct process *process = self();
	struct open_file *file = open_file_of(process, descriptor);

	if (file == NULL)
		return -EBADF;
	if (wanted == descriptor)
		return wanted;
	if (wanted < 0)
		wanted = find_free_descriptor(process, 0);
	if (wanted < 0 || wanted >= PROCESS_MOST_OPEN_FILES)
		return -EMFILE;

	close_for(process, wanted);	/* fine if it was not open */
	process->descriptors[wanted] = process->descriptors[descriptor];
	process->close_on_exec[wanted] = false;
	file->holder_count = file->holder_count + 1;
	return wanted;
}

/* process_duplicate_from - a second descriptor, numbered @lowest or higher */
int process_duplicate_from(int descriptor, int lowest)
{
	int wanted = find_free_descriptor(self(), lowest);

	if (wanted < 0)
		return wanted;
	return process_duplicate(descriptor, wanted);
}

int process_current_directory(void)
{
	return self()->current_directory;
}

void process_set_current_directory(int number)
{
	self()->current_directory = number;
}

void process_mark_close_on_exec(int descriptor, bool marked)
{
	if (open_file_of(self(), descriptor) != NULL)
		self()->close_on_exec[descriptor] = marked;
}

/* process_close_marked - closes what must not reach a new program */
void process_close_marked(void)
{
	struct process *process = self();
	int descriptor;

	for (descriptor = 0; descriptor < PROCESS_MOST_OPEN_FILES;
	     descriptor++) {
		if (process->close_on_exec[descriptor])
			close_for(process, descriptor);
	}
}
