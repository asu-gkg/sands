/*
 * task.h - the programs that run inside a box
 *
 * A box can hold several tasks. Each task is one program with its own stack.
 * The tasks take turns: a task runs until it calls task_yield() or finishes,
 * then the next one runs. Committing the box captures all of them together.
 */

#pragma once

#include <stddef.h>

/* the most tasks one box can hold at the same time */
#define TASK_MAX	8

/*
 * For programs inside the box.
 */

/* starts @program as a new task; returns its id, or -1 if the box is full */
int task_spawn(void (*program)(void));
/* pauses the calling task so that the others can have their turn */
void task_yield(void);
/* ends the calling task; returning from the program does the same */
void task_exit(void);

/*
 * For the box itself. Programs must not call these.
 */

/* how many bytes of the box's memory the tasks need for themselves */
size_t task_area_size(void);
/* tells the tasks where that memory is; it must start out as all zeroes */
void task_area_init(void *memory);
/* gives every task one turn, then returns */
void task_run_round(void);
