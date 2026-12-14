/*
 * task.c - the programs inside a box, and taking turns between them
 *
 * Every task has its own registers and its own stack. Both are kept in the
 * box's memory, so a copy of that memory captures every task at once.
 */

#include <ucontext.h>

#include <sands/task.h>

#define TASK_STACK_SIZE	(64 * 1024)

enum task_state {
	TASK_UNUSED = 0,	/* this entry of the table is free */
	TASK_RUNNABLE,		/* this task wants another turn */
};

struct task {
	enum task_state	state;
	void		(*program)(void);
	ucontext_t	registers;	/* saved while the task is paused */
};

/* everything the tasks need; it sits at the start of the box's memory */
struct task_area {
	int		running_task;	/* the id of the task having its turn */
	struct task	tasks[TASK_MAX];
	char		stacks[TASK_MAX][TASK_STACK_SIZE];
};

static struct task_area *area;
/* the host's registers while a task runs; these are not part of the box */
static ucontext_t host_registers;

size_t task_area_size(void)
{
	return sizeof(struct task_area);
}

void task_area_init(void *memory)
{
	area = memory;
}

/* task_run_round - gives every runnable task one turn, in table order */
void task_run_round(void)
{
	struct task *task;
	int task_id;

	for (task_id = 0; task_id < TASK_MAX; task_id++) {
		task = &area->tasks[task_id];
		if (task->state != TASK_RUNNABLE)
			continue;
		area->running_task = task_id;
		swapcontext(&host_registers, &task->registers);
	}
}

/* task_yield - saves the calling task's registers and returns to the host */
void task_yield(void)
{
	struct task *task = &area->tasks[area->running_task];

	swapcontext(&task->registers, &host_registers);
}

/* task_exit - frees the calling task's table entry and returns to the host */
void task_exit(void)
{
	area->tasks[area->running_task].state = TASK_UNUSED;
	setcontext(&host_registers);
}

/* the first function of every task: runs its program, then ends the task */
static void start_task(void)
{
	struct task *task = &area->tasks[area->running_task];

	task->program();
	task_exit();
}

/* returns the id of a table entry that no task is using, or -1 */
static int find_unused_task(void)
{
	int task_id;

	for (task_id = 0; task_id < TASK_MAX; task_id++) {
		if (area->tasks[task_id].state == TASK_UNUSED)
			return task_id;
	}
	return -1;
}

/* task_spawn - prepares a new task that starts @program on its first turn */
int task_spawn(void (*program)(void))
{
	struct task *task;
	int task_id = find_unused_task();

	if (task_id < 0)
		return -1;

	task = &area->tasks[task_id];
	task->state = TASK_RUNNABLE;
	task->program = program;

	/* point the new task's registers at its own stack and at start_task */
	getcontext(&task->registers);
	task->registers.uc_stack.ss_sp = area->stacks[task_id];
	task->registers.uc_stack.ss_size = TASK_STACK_SIZE;
	makecontext(&task->registers, start_task, 0);
	return task_id;
}
