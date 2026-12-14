/*
 * box.c - the smallest sandbox: one block of memory
 *
 * Everything the guest is lives in the block. The start of it belongs to
 * the threads (their registers and stacks); the rest is the guest's data.
 * A snapshot of the block therefore captures the guest completely.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/wait.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>
#include <sands/loader.h>
#include <sands/memory.h>
#include <sands/pipe.h>
#include <sands/process.h>
#include <sands/remote.h>
#include <sands/shared.h>
#include <sands/snap.h>
#include <sands/startup.h>
#include <sands/store.h>
#include <sands/syscall.h>
#include <sands/thread.h>

/* room for the process state, the pipes and the file system */
#define PROCESS_AREA_SIZE	(4 * MEMORY_PAGE_SIZE)
#define PIPE_AREA_SIZE		MEMORY_PAGE_SIZE
#define FS_AREA_SIZE		(256UL * 1024 * 1024)
/* the data: one space for each process */
#define SPACE_SIZE	(128UL * 1024 * 1024)
#define DATA_SIZE	(PROCESS_MAX * SPACE_SIZE)

static char *box_memory;

/* returns @size made larger, if need be, to fill whole pages */
static size_t in_whole_pages(size_t size)
{
	size_t page_count = size / MEMORY_PAGE_SIZE;

	if (size % MEMORY_PAGE_SIZE != 0)
		page_count = page_count + 1;
	return page_count * MEMORY_PAGE_SIZE;
}

/*
 * The box's memory, in order: the threads, the process state, the pipes,
 * the file system, the data. Each part starts on a page of its own, which
 * a loaded program requires.
 */
static size_t process_area_offset(void)
{
	return in_whole_pages(thread_area_size());
}

static size_t pipe_area_offset(void)
{
	return process_area_offset() + PROCESS_AREA_SIZE;
}

static size_t fs_area_offset(void)
{
	return pipe_area_offset() + PIPE_AREA_SIZE;
}

static size_t data_offset(void)
{
	return fs_area_offset() + FS_AREA_SIZE;
}

/* box_init - creates an empty box; add threads to it with thread_spawn() */
void box_init(void)
{
	shared_init();
	store_init();
	snap_init();
	box_memory = memory_create(data_offset() + DATA_SIZE);
	thread_area_init(box_memory);
	process_init(box_memory + process_area_offset(),
		     box_memory + data_offset(), SPACE_SIZE);
	pipe_area_init(box_memory + pipe_area_offset());
	fs_init(box_memory + fs_area_offset(), FS_AREA_SIZE);
	syscall_init();
}

/* box_mem - returns the start of the guest's data */
void *box_mem(void)
{
	return box_memory + data_offset();
}

/* box_import - copies a host file or directory tree into the box */
int box_import(const char *host_path, const char *box_path)
{
	return import_from_host(host_path, box_path);
}

/* box_load - imports the executable at @host_path, then starts it */
int box_load(const char *host_path)
{
	if (box_import(host_path, "/program") < 0)
		return -1;
	return box_start("/program");
}

/* box_start - starts the executable at @path with its name as argument */
int box_start(const char *path)
{
	return box_start_with(path, 1, &path);
}

/*
 * Copies the program's arguments into the page at @page, where the program
 * can read them, and notes where each one went. The last bytes of the page
 * are left for the random bytes.
 */
static const void *place_arguments(char *page, int argument_count,
				   const char *const *arguments,
				   struct startup_facts *facts)
{
	char *random_bytes = page + MEMORY_PAGE_SIZE - STARTUP_RANDOM_SIZE;
	char *next = page;
	int i;

	facts->argument_count = 0;
	for (i = 0; i < argument_count && i < STARTUP_MOST_ARGUMENTS; i++) {
		if (next + strlen(arguments[i]) + 1 > random_bytes)
			break;		/* no room for the rest */
		strcpy(next, arguments[i]);
		facts->arguments[i] = next;
		facts->argument_count = i + 1;
		next = next + strlen(arguments[i]) + 1;
	}
	if (getrandom(random_bytes, STARTUP_RANDOM_SIZE, 0) < 0)
		abort();
	return random_bytes;
}

/*
 * Loads the interpreter that @program asks for right after the program,
 * at @where. Returns how many bytes it takes, or -1.
 */
static long load_interpreter(const struct loaded_program *program,
			     char *where, size_t room,
			     struct loaded_program *interpreter)
{
	int file_number = fs_lookup(FS_TOP, program->interpreter);

	if (file_number < 0)
		return -1;
	if (!loader_load(file_number, where, room, interpreter))
		return -1;
	return in_whole_pages(interpreter->size);
}

/* box_start_with - loads the executable at @path and starts a thread in it */
int box_start_with(const char *path, int argument_count,
		   const char *const *arguments)
{
	struct loaded_program program, interpreter;
	struct startup_facts facts = { .program = &program };
	unsigned long startup_words[STARTUP_MOST_WORDS];
	char *space, *end, *next;
	void *entry;
	long size;
	int file_number = fs_lookup(FS_TOP, path);
	int process, thread;

	if (file_number < 0)
		return -1;
	process = process_create(0);
	if (process < 0)
		return -1;
	space = process_space(process);
	end = space + SPACE_SIZE;
	/* the loader needs zeroes where an earlier program may have been */
	process_clear_space(process);
	if (!loader_load(file_number, space, SPACE_SIZE, &program))
		return -1;
	next = space + in_whole_pages(program.size);
	entry = program.entry;

	/* a program that names an interpreter is started in the interpreter */
	if (program.interpreter[0] != '\0') {
		size = load_interpreter(&program, next, end - next,
					&interpreter);
		if (size < 0)
			return -1;
		facts.interpreter_base = next;
		entry = interpreter.entry;
		next = next + size;
	}

	/* then one page for the arguments and the random bytes */
	facts.random_bytes = place_arguments(next, argument_count, arguments,
					     &facts);
	next = next + MEMORY_PAGE_SIZE;

	/* and after that the heap, which may grow towards the end */
	process_use_own_space(process, next);
	thread = thread_spawn_at(entry, startup_words,
				 startup_fill(startup_words, &facts));
	if (thread < 0)
		return -1;
	process_set_thread(process, thread);
	return thread;
}

/* box_run - gives every thread in the box one turn */
bool box_run(void)
{
	return thread_run_round() > 0;
}

/* box_commit - saves the paused guest: every thread and all the data */
struct snap *box_commit(void)
{
	return snap_take();
}

/* box_checkout - puts the guest back to where it was at @snap */
void box_checkout(struct snap *snap)
{
	snap_restore(snap);
}

/* box_release - the caller no longer needs @snap */
void box_release(struct snap *snap)
{
	snap_release(snap);
}

/* box_size - how many bytes the whole box is */
size_t box_size(void)
{
	return memory_page_count() * MEMORY_PAGE_SIZE;
}

/* box_snap_size - how many bytes @snap stores itself */
size_t box_snap_size(const struct snap *snap)
{
	return snap_stored_size(snap);
}

/* box_stored_size - how many bytes all the snapshots not yet freed store */
size_t box_stored_size(void)
{
	return snap_total_stored_size();
}

/* box_set_storage_limit - sets the most bytes the snapshots may store */
void box_set_storage_limit(size_t bytes)
{
	store_set_limit(bytes);
}

/* box_fork - makes a copy of this process, box and snapshots included */
int box_fork(void)
{
	int copy_id;

	/* print what is still buffered, or both processes would print it */
	fflush(NULL);

	/* the kernel shares the memory and copies a page only when written */
	copy_id = fork();
	if (copy_id < 0)
		abort();
	if (copy_id == 0)
		snap_copy_started();
	return copy_id;
}

/* box_wait - waits until the copy @copy_id has exited */
int box_wait(int copy_id)
{
	int status;

	if (waitpid(copy_id, &status, 0) < 0)
		abort();
	return WEXITSTATUS(status);
}

/* box_tag - gives @snap the name @name */
void box_tag(const char *name, struct snap *snap)
{
	snap_tag(name, snap);
}

/* box_find_tag - returns the snapshot called @name, or NULL */
struct snap *box_find_tag(const char *name)
{
	return snap_find_tag(name);
}

/* box_push - uploads @snap to the depot under @name */
long box_push(int depot, const char *name, struct snap *snap)
{
	return remote_push(depot, name, snap);
}

/* box_pull - downloads the snapshot called @name from the depot */
struct snap *box_pull(int depot, const char *name)
{
	long fetched;

	return remote_pull(depot, name, &fetched);
}
