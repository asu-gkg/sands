/*
 * shared.h - memory that the box and all of its copies see as one
 *
 * After box_fork() each process has its own private memory: what one writes
 * the others do not see. Shared memory is the exception. A change made by
 * one process is seen by all, and every process finds it at the same
 * address, so pointers into it mean the same thing everywhere.
 *
 * The snapshot tree and the page store live here. That is what lets one
 * copy restore a snapshot that another copy took.
 *
 * Because several processes use it at once, a process must hold the lock
 * while it reads or changes anything in shared memory.
 */

#pragma once

#include <stddef.h>

/* sets up the shared memory; must happen before the first box_fork() */
void shared_init(void);

/* waits until no other process holds the lock, then takes it */
void shared_lock(void);
/* gives the lock back */
void shared_unlock(void);

/*
 * how many bytes of shared memory were ever handed out: the stored pages
 * and everything kept about them
 */
size_t shared_used_size(void);
/* returns @size bytes of shared memory, all zeroes; needs the lock */
void *shared_alloc(size_t size);
/* gives memory from shared_alloc() back; needs the lock */
void shared_free(void *memory);
