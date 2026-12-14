/*
 * shared.c - memory that the box and all of its copies see as one
 *
 * One large region is mapped as shared before any fork. Every copy inherits
 * the mapping at the same address. The region starts with a header that
 * holds the lock and the bookkeeping of the allocator.
 */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include <sands/shared.h>

/* address space set aside; real memory is only used for what is touched */
#define REGION_SIZE	(64UL * 1024 * 1024 * 1024)

/* blocks are handed out in multiples of BLOCK_UNIT bytes */
#define BLOCK_UNIT	64
#define MOST_UNITS	4096
/*
 * A block of more units than that is "big". Big blocks come in a few
 * sizes only: MOST_UNITS times 2, 4, 8, ... up to 2^BIG_SIZE_COUNT.
 */
#define BIG_SIZE_COUNT	16

struct free_block {
	struct free_block	*next;
};

struct region_header {
	pthread_mutex_t		lock;
	size_t			used_size;	/* bytes handed out so far */
	size_t			ready_size;	/* bytes that have real memory */
	/* blocks given back, one list for each size in units */
	struct free_block	*free_blocks[MOST_UNITS + 1];
	/* the same for big blocks, one list for each of their sizes */
	struct free_block	*big_free_blocks[BIG_SIZE_COUNT + 1];
};

static struct region_header *region;

/* shared_init - maps the region and sets up the lock */
void shared_init(void)
{
	pthread_mutexattr_t lock_settings;

	region = mmap(NULL, REGION_SIZE, PROT_READ | PROT_WRITE,
		      MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (region == MAP_FAILED)
		abort();
	region->used_size = sizeof(struct region_header);

	/* the lock must be told that several processes will use it */
	pthread_mutexattr_init(&lock_settings);
	pthread_mutexattr_setpshared(&lock_settings, PTHREAD_PROCESS_SHARED);
	pthread_mutex_init(&region->lock, &lock_settings);
}

/* shared_lock - waits until no other process holds the lock, then takes it */
void shared_lock(void)
{
	pthread_mutex_lock(&region->lock);
}

/* shared_unlock - gives the lock back */
void shared_unlock(void)
{
	pthread_mutex_unlock(&region->lock);
}

/* every block starts with a note of its size, which shared_free() reads */
struct block_header {
	size_t	unit_count;
};

/* how many units a big block of size number @big_size has */
static size_t big_units(int big_size)
{
	return (size_t)MOST_UNITS << big_size;
}

/* the number of the smallest big size that holds @unit_count units */
static int big_size_of(size_t unit_count)
{
	int big_size = 1;

	while (big_units(big_size) < unit_count)
		big_size = big_size + 1;
	if (big_size > BIG_SIZE_COUNT)
		abort();
	return big_size;
}

/* returns how many units a block needs to hold @size bytes and its header */
static size_t units_needed(size_t size)
{
	size_t block_size = sizeof(struct block_header) + size;
	size_t unit_count = block_size / BLOCK_UNIT;

	if (block_size % BLOCK_UNIT != 0)
		unit_count = unit_count + 1;
	if (unit_count > MOST_UNITS)
		return big_units(big_size_of(unit_count));
	return unit_count;
}

/* the list of returned blocks that have exactly @unit_count units */
static struct free_block **free_list_of(size_t unit_count)
{
	if (unit_count > MOST_UNITS)
		return &region->big_free_blocks[big_size_of(unit_count)];
	return &region->free_blocks[unit_count];
}

/* real memory is put behind the region this many bytes at a time */
#define READY_STEP	(4UL * 1024 * 1024)

/*
 * Makes sure the first @size bytes of the region have real memory behind
 * them. Linux would give each page its memory when it is first touched,
 * one costly step per page; asking for many pages at once is much cheaper.
 */
static void make_ready(size_t size)
{
	size_t step_count;

	if (size <= region->ready_size)
		return;
	step_count = (size - region->ready_size + READY_STEP - 1) / READY_STEP;
	madvise((char *)region + region->ready_size, step_count * READY_STEP,
		MADV_POPULATE_WRITE);
	region->ready_size = region->ready_size + step_count * READY_STEP;
}

/* takes a block of @unit_count units: a returned one if any, else a new one */
static struct block_header *take_block(size_t unit_count)
{
	struct free_block **free_list = free_list_of(unit_count);
	struct free_block *returned = *free_list;
	struct block_header *block;

	if (returned != NULL) {
		*free_list = returned->next;
		return (struct block_header *)returned;
	}

	if (region->used_size + unit_count * BLOCK_UNIT > REGION_SIZE) {
		fputs("sands: the shared memory is full\n", stderr);
		abort();
	}
	block = (struct block_header *)((char *)region + region->used_size);
	region->used_size = region->used_size + unit_count * BLOCK_UNIT;
	make_ready(region->used_size);
	return block;
}

/* shared_used_size - bytes of the region that were ever handed out */
size_t shared_used_size(void)
{
	return region->used_size;
}

/* shared_alloc - returns @size bytes of shared memory, all zeroes */
void *shared_alloc(size_t size)
{
	size_t unit_count = units_needed(size);
	struct block_header *block = take_block(unit_count);
	void *memory = block + 1;	/* what follows the header */

	block->unit_count = unit_count;
	memset(memory, 0, size);
	return memory;
}

/* shared_free - puts the block on the list of returned blocks of its size */
void shared_free(void *memory)
{
	struct block_header *block = (struct block_header *)memory - 1;
	struct free_block **free_list = free_list_of(block->unit_count);
	struct free_block *returned = (struct free_block *)block;

	returned->next = *free_list;
	*free_list = returned;
}
