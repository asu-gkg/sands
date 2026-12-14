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
#define MOST_UNITS	128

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
