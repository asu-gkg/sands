/*
 * process.h - what the box keeps for the program running in it, apart from
 * its threads
 *
 * For now that is the program's heap: the stretch of memory right after the
 * program that it grows and shrinks to get room for its data.
 *
 * This state lives in the box's memory, so it is committed and checked out
 * with everything else.
 */

#pragma once

#include <stddef.h>

/* how many bytes of the box's memory the process state needs */
size_t process_state_size(void);
/* tells the process where that memory is; it must start out as all zeroes */
void process_init(void *state_memory);

/* the heap starts empty at @start and may grow up to @limit */
void process_set_heap(void *start, void *limit);
/*
 * Moves the end of the heap to @wanted, if that lies between its start and
 * its limit. Returns where the heap ends afterwards. This is what the "brk"
 * system call does.
 */
void *process_move_heap_end(void *wanted);
