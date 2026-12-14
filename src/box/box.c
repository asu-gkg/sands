/*
 * box.c - the smallest sandbox: one block of memory
 *
 * Everything the guest is lives in the block. The start of it belongs to
 * the tasks (their registers and stacks); the rest is the guest's data.
 * Copying the block therefore captures the guest completely.
 */

#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include <sands/box.h>
#include <sands/task.h>

#define DATA_SIZE	(128 * 1024)

/* a snapshot is a copy of the whole block */
struct snap {
	size_t	size;
	char	memory_copy[];
};

static char *box_memory;
static size_t box_memory_size;

/* box_init - creates the box; @guest starts on the first box_run() */
void box_init(void (*guest)(void))
{
	box_memory_size = task_area_size() + DATA_SIZE;
	box_memory = mmap(NULL, box_memory_size, PROT_READ | PROT_WRITE,
			  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (box_memory == MAP_FAILED)
		abort();

	task_area_init(box_memory);
	task_spawn(guest);
}

/* box_mem - returns the start of the guest's data */
void *box_mem(void)
{
	return box_memory + task_area_size();
}

/* box_run - gives every task in the box one turn */
void box_run(void)
{
	task_run_round();
}

/* box_yield - called by the guest to pause itself */
void box_yield(void)
{
	task_yield();
}

/* box_commit - saves the paused guest: every task and all the data */
struct snap *box_commit(void)
{
	struct snap *snap = malloc(sizeof(*snap) + box_memory_size);

	snap->size = box_memory_size;
	memcpy(snap->memory_copy, box_memory, box_memory_size);
	return snap;
}

/* box_checkout - puts the guest back to where it was at @snap */
void box_checkout(const struct snap *snap)
{
	memcpy(box_memory, snap->memory_copy, snap->size);
}
