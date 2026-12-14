/*
 * shared.c - memory that the box and all of its copies see as one
 *
 * One large region is mapped as shared before any fork. Every copy inherits
 * the mapping at the same address. The region starts with a header that
 * holds the lock and the bookkeeping of the allocator.
 */

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include <sands/shared.h>

/* address space set aside; real memory is only used for what is touched */
#define REGION_SIZE	(256UL * 1024 * 1024)

/* blocks are handed out in multiples of BLOCK_UNIT bytes */
#define BLOCK_UNIT	64
#define MOST_UNITS	4096

struct free_block {
	struct free_block	*next;
};

struct region_header {
	pthread_mutex_t		lock;
	size_t			used_size;	/* bytes handed out so far */
	/* blocks given back, one list for each size in units */
	struct free_block	*free_blocks[MOST_UNITS + 1];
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

/* returns how many units a block needs to hold @size bytes and its header */
static size_t units_needed(size_t size)
{
	size_t block_size = sizeof(struct block_header) + size;
	size_t unit_count = block_size / BLOCK_UNIT;

	if (block_size % BLOCK_UNIT != 0)
		unit_count = unit_count + 1;
	if (unit_count > MOST_UNITS)
		abort();
	return unit_count;
}

/* takes a block of @unit_count units: a returned one if any, else a new one */
static struct block_header *take_block(size_t unit_count)
{
	struct free_block *returned = region->free_blocks[unit_count];
	struct block_header *block;

	if (returned != NULL) {
		region->free_blocks[unit_count] = returned->next;
		return (struct block_header *)returned;
	}

	if (region->used_size + unit_count * BLOCK_UNIT > REGION_SIZE)
		abort();
	block = (struct block_header *)((char *)region + region->used_size);
	region->used_size = region->used_size + unit_count * BLOCK_UNIT;
	return block;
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
	size_t unit_count = block->unit_count;
	struct free_block *returned = (struct free_block *)block;

	returned->next = region->free_blocks[unit_count];
	region->free_blocks[unit_count] = returned;
}
