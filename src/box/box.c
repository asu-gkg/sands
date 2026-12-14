/*
 * box.c - the smallest sandbox: one block of memory
 *
 * Everything the guest is lives in the block. The start of it belongs to
 * the threads (their registers and stacks); the rest is the guest's data.
 * A snapshot of the block therefore captures the guest completely.
 */

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/loader.h>
#include <sands/memory.h>
#include <sands/shared.h>
#include <sands/snap.h>
#include <sands/store.h>
#include <sands/syscall.h>
#include <sands/thread.h>

#define DATA_SIZE	(1024 * 1024)

static char *box_memory;

/* box_init - creates an empty box; add threads to it with thread_spawn() */
void box_init(void)
{
	shared_init();
	store_init();
	snap_init();
	box_memory = memory_create(thread_area_size() + DATA_SIZE);
	thread_area_init(box_memory);
	syscall_init();
}

/* box_mem - returns the start of the guest's data */
void *box_mem(void)
{
	return box_memory + thread_area_size();
}

/* box_load - loads the executable at @path and starts a thread in it */
int box_load(const char *path)
{
	struct loaded_program program;

	if (!loader_load(path, box_mem(), DATA_SIZE, &program))
		return -1;
	return thread_spawn_at(program.entry);
}

/* box_run - gives every thread in the box one turn */
void box_run(void)
{
	thread_run_round();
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
