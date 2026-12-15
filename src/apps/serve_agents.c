/*
 * serve_agents.c - a few boxes serve many agents, each only while it acts
 *
 * An agent spends nearly all its time waiting for its language model. Here
 * an agent holds no box while it waits: its state is a snapshot. When the
 * model's answer arrives the box is checked out to that snapshot, does the
 * agent's next step, and is committed again. Then another agent has it.
 *
 * Every agent replays a recorded run of the DeltaBox paper, with the
 * waits for the model that were recorded. There can be several tasks, each
 * with its own repository and run; the agents take them in turn. Agents
 * of the same task start from one snapshot of the worker prepared for it.
 *
 * Usage, from the top directory of the project:
 *	SANDS_PYTHON=/path/to/bin/python3 build/serve_agents \
 *		WORKER_DIRECTORY AGENT_COUNT SERVER_COUNT TASK_DIRECTORY...
 *
 * A TASK_DIRECTORY holds the task's source tree, as "repo", and its run,
 * as "schedule.txt". SERVER_COUNT processes serve the agents together. An
 * agent is not tied to one of them: each of its steps is done by whichever
 * process is free.
 */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/worker.h>

#define ID_SIZE		32
#define MOST_STEPS	128
#define LINE_SIZE	WORKER_ANSWER_SIZE

/* one step of the recorded run, as the schedule gives it */
struct step {
	bool	is_restore;	/* go back to an earlier step; else act */
	char	id[ID_SIZE];	/* of the checkpoint made, or gone back to */
	int	target;		/* for a restore: the step gone back to */
	double	wait_ms;	/* the wait for the model before acting */
	char	*order;		/* what the worker is to do */
};

/* a task: a repository, and the recorded run of an agent working on it */
struct task {
	struct step	steps[MOST_STEPS];
	int		step_count;
	struct snap	*prepared;	/* the worker, ready for step 0 */
};

/* the step of @task that made the checkpoint called @id */
static int step_with_id(const struct task *task, const char *id)
{
	int number;

	for (number = 0; number < task->step_count; number++) {
		if (!task->steps[number].is_restore &&
		    strcmp(task->steps[number].id, id) == 0)
			return number;
	}
	printf("the schedule restores %s, which was never made\n", id);
	exit(1);
}

/*
 * Reads the steps of @task from @schedule: see
 * tools/deltabox/make_schedule.py for its lines.
 */
static void load_schedule(struct task *task, FILE *schedule)
{
	static char line[LINE_SIZE];
	struct step *step;
	double wait_ms = 0;
	char *rest;

	while (fgets(line, LINE_SIZE, schedule) != NULL) {
		line[strcspn(line, "\n")] = '\0';
		if (line[0] == 'W') {
			wait_ms = atof(line + 2);
			continue;
		}
		step = &task->steps[task->step_count];
		step->is_restore = line[0] == 'R';
		rest = strchr(line + 2, ' ');
		if (rest != NULL) {
			*rest = '\0';
			step->order = strdup(rest + 1);
		}
		strncpy(step->id, line + 2, ID_SIZE - 1);
		if (step->is_restore)
			step->target = step_with_id(task, step->id);
		step->wait_ms = wait_ms;
		wait_ms = 0;
		task->step_count = task->step_count + 1;
	}
}

/*
 * An agent. While it waits for its model it is nothing but this record:
 * the box holds some other agent's memory, or none.
 */
struct agent {
	const struct task *task;	/* what it works on */
	struct snap	*state;		/* its memory, as of its last step */
	struct snap	*checkpoints[MOST_STEPS];	/* after each step */
	int		next_step;	/* the step it does next */
	double		ready_at_ms;	/* when its model's answer arrives */
	bool		is_being_served;	/* a process has taken it */
};

/* what the whole service has done so far */
struct totals {
	pthread_mutex_t	lock;	/* held to choose an agent, or to change these */
	int	unfinished;	/* agents that still have steps to do */
	int	served;		/* steps done, by all agents together */
	double	busy_ms;	/* time spent on those steps */
};

/*
 * The agents, the totals and the delays are in memory that copies of this
 * process share with it (see box_fork()), so that later several processes
 * can serve the same agents.
 */
static struct agent *agents;
static struct totals *totals;
static double *delays;		/* for each step done: its wait for a box */
static int agent_count;
static char answer[WORKER_ANSWER_SIZE];
/* the task of the agent this process served last: what its box holds */
static const struct task *task_in_box;

/* returns @size zeroed bytes that copies of this process will share */
static void *share(size_t size)
{
	void *memory = mmap(NULL, size, PROT_READ | PROT_WRITE,
			    MAP_SHARED | MAP_ANONYMOUS, -1, 0);

	if (memory == MAP_FAILED) {
		puts("no memory for the agents");
		exit(1);
	}
	return memory;
}

/* the clock, in milliseconds */
static double now_ms(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 1000.0 + now.tv_nsec / 1000000.0;
}

/*
 * All agents replay the same run. So that they do not all want the box at
 * the same instants, each wait is made longer or shorter by a random part:
 * this returns a factor between 0.5 and 1.5.
 */
static double spread(void)
{
	return 0.5 + (double)rand() / RAND_MAX;
}

/* whether @agent has done every step of its task's run */
static bool is_finished(const struct agent *agent)
{
	return agent->next_step == agent->task->step_count;
}

/*
 * Moves @agent past the restores that come next in the run. Going back
 * to an earlier step needs no box: the agent's state simply becomes the
 * snapshot of that step. Then notes when its next answer will arrive.
 */
static void look_ahead(struct agent *agent)
{
	const struct step *step = &agent->task->steps[agent->next_step];

	while (!is_finished(agent) && step->is_restore) {
		agent->state = agent->checkpoints[step->target];
		agent->next_step = agent->next_step + 1;
		step = &agent->task->steps[agent->next_step];
	}
	if (!is_finished(agent))
		agent->ready_at_ms = now_ms() + step->wait_ms * spread();
}

/* gives @agent the box for one step: its memory comes in, and goes out */
static void serve(struct agent *agent)
{
	const struct step *step = &agent->task->steps[agent->next_step];

	task_in_box = agent->task;
	box_checkout(agent->state);
	if (!worker_order(step->order, answer))
		printf("an action failed: %.200s\n", answer);
	agent->state = box_commit();
	agent->checkpoints[agent->next_step] = agent->state;
	agent->next_step = agent->next_step + 1;
	look_ahead(agent);
}

/* about what it costs to switch the box to an agent of another task */
#define TASK_SWITCH_MS	50.0
/* an agent of another task is not passed over when it has waited this long */
#define PATIENCE_MS	500.0

/* whether @agent may be served and its answer arrives before @other's */
static bool is_before(const struct agent *agent, const struct agent *other)
{
	if (is_finished(agent) || agent->is_being_served)
		return false;
	return other == NULL || agent->ready_at_ms < other->ready_at_ms;
}

/*
 * The agent to serve next, among those that are unfinished and that no
 * process is serving; NULL if there is none.
 *
 * Switching to an agent of the task whose memory the box already holds
 * changes few pages; switching to another task changes many. So an agent
 * of the same task goes first if its answer is there, or will be sooner
 * than a switch of task would take. That holds unless the agent whose
 * answer arrived first of all has waited too long.
 */
static struct agent *next_agent(void)
{
	struct agent *first = NULL;
	struct agent *first_of_task = NULL;
	double now = now_ms();
	int number;

	for (number = 0; number < agent_count; number++) {
		if (is_before(&agents[number], first))
			first = &agents[number];
		if (agents[number].task == task_in_box &&
		    is_before(&agents[number], first_of_task))
			first_of_task = &agents[number];
	}
	if (first_of_task != NULL &&
	    first_of_task->ready_at_ms <= now + TASK_SWITCH_MS &&
	    now - first->ready_at_ms < PATIENCE_MS)
		return first_of_task;
	return first;
}

/* sleeps until the clock shows @time_ms; returns at once if it is later */
static void wait_until(double time_ms)
{
	struct timespec wake_time;

	wake_time.tv_sec = (time_t)(time_ms / 1000.0);
	wake_time.tv_nsec = (long)((time_ms - wake_time.tv_sec * 1000.0) *
				   1000000.0);
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake_time, NULL);
}

static int compare_times(const void *first, const void *second)
{
	double first_time = *(const double *)first;
	double second_time = *(const double *)second;

	if (first_time < second_time)
		return -1;
	return first_time > second_time;
}

/*
 * Takes the agent this process is to serve next, so that no other process
 * takes it too. Stores NULL if every agent left is with another process.
 * Returns false once all agents have finished the run.
 */
static bool take_agent(struct agent **taken)
{
	bool is_work_left;

	pthread_mutex_lock(&totals->lock);
	*taken = next_agent();
	if (*taken != NULL)
		(*taken)->is_being_served = true;
	is_work_left = totals->unfinished > 0;
	pthread_mutex_unlock(&totals->lock);
	return is_work_left;
}

/* gives @agent back after a step that took @busy_ms, begun @delay_ms late */
static void return_agent(struct agent *agent, double delay_ms, double busy_ms)
{
	pthread_mutex_lock(&totals->lock);
	delays[totals->served] = delay_ms;
	totals->served = totals->served + 1;
	totals->busy_ms = totals->busy_ms + busy_ms;
	if (is_finished(agent))
		totals->unfinished = totals->unfinished - 1;
	agent->is_being_served = false;
	pthread_mutex_unlock(&totals->lock);
}

/* serves agents, one step at a time, until all have finished the run */
static void serve_until_done(void)
{
	double serve_start_ms, delay_ms;
	struct agent *agent;

	while (take_agent(&agent)) {
		if (agent == NULL) {
			wait_until(now_ms() + 1);
			continue;
		}
		wait_until(agent->ready_at_ms);
		serve_start_ms = now_ms();
		delay_ms = serve_start_ms - agent->ready_at_ms;
		serve(agent);
		return_agent(agent, delay_ms, now_ms() - serve_start_ms);
	}
}

/*
 * Prints how long the answers had to wait because the box was busy with
 * another agent, and how much of the @run_ms the box was busy at all.
 */
static void report(double run_ms)
{
	int served = totals->served;

	qsort(delays, served, sizeof(double), compare_times);
	printf("%d agents did %d steps in %.1f s\n", agent_count, served,
	       run_ms / 1000.0);
	printf("a step waited for the box: %.2f ms in the middle case, "
	       "%.2f ms for 99 of 100, %.2f ms at worst\n",
	       delays[served / 2], delays[served * 99 / 100],
	       delays[served - 1]);
	printf("the boxes were busy for %.0f%% of one box's time, "
	       "%.2f ms for a step\n",
	       100.0 * totals->busy_ms / run_ms, totals->busy_ms / served);
}

/* makes the lock of the totals one that several processes can use */
static void init_totals(void)
{
	pthread_mutexattr_t lock_settings;

	pthread_mutexattr_init(&lock_settings);
	pthread_mutexattr_setpshared(&lock_settings, PTHREAD_PROCESS_SHARED);
	pthread_mutex_init(&totals->lock, &lock_settings);
	totals->unfinished = agent_count;
}

#define MOST_SERVERS	128

/*
 * Serves all agents with @server_count processes: this one and copies of
 * it, each with its own box. Returns when every agent has finished.
 */
static void serve_with(int server_count)
{
	int copy_ids[MOST_SERVERS];
	int number;

	for (number = 1; number < server_count; number++) {
		copy_ids[number] = box_fork();
		if (copy_ids[number] == 0) {
			/* or all copies would draw the same random waits */
			srand(getpid());
			serve_until_done();
			exit(0);
		}
	}
	serve_until_done();
	for (number = 1; number < server_count; number++)
		box_wait(copy_ids[number]);
}

#define MOST_TASKS	16
#define PATH_SIZE	512

static struct task tasks[MOST_TASKS];
static int task_count;

/*
 * Makes @task from @directory, which holds the task's source tree as
 * "repo" and its recorded run as "schedule.txt": reads the run, and has
 * a worker read the sources. The box must hold what worker_import() put
 * there and nothing else. Returns false if that fails.
 */
static bool prepare_task(struct task *task, const char *python,
			 const char *directory)
{
	char path[PATH_SIZE];
	FILE *schedule;

	snprintf(path, PATH_SIZE, "%s/schedule.txt", directory);
	schedule = fopen(path, "r");
	if (schedule == NULL)
		return false;
	load_schedule(task, schedule);
	fclose(schedule);

	snprintf(path, PATH_SIZE, "%s/repo", directory);
	if (!worker_start(python, path))
		return false;
	task->prepared = box_commit();
	return true;
}

/* prepares one task from each of the @count @directories */
static bool prepare_tasks(const char *python, const char *worker_directory,
			  char **directories, int count)
{
	struct snap *imported;

	if (!worker_import(python, worker_directory))
		return false;
	/* every task starts from this: the programs, and no repository */
	imported = box_commit();
	for (task_count = 0; task_count < count; task_count++) {
		box_checkout(imported);
		if (!prepare_task(&tasks[task_count], python,
				  directories[task_count])) {
			printf("no task in %s\n", directories[task_count]);
			return false;
		}
	}
	return true;
}

/* the agents do not all begin at once, but spread over this long */
#define START_SPREAD_MS	5000.0

/*
 * Makes the agents; they take the tasks in turn. Each begins at a random
 * moment of the first seconds, as users would not all arrive together.
 */
static void make_agents(void)
{
	double start_delay_ms;
	int number;

	agents = share(agent_count * sizeof(struct agent));
	totals = share(sizeof(struct totals));
	delays = share(agent_count * MOST_STEPS * sizeof(double));
	init_totals();
	for (number = 0; number < agent_count; number++) {
		agents[number].task = &tasks[number % task_count];
		agents[number].state = agents[number].task->prepared;
		look_ahead(&agents[number]);
		start_delay_ms = START_SPREAD_MS * rand() / RAND_MAX;
		agents[number].ready_at_ms += start_delay_ms;
	}
}

int main(int argument_count, char **arguments)
{
	const char *python = getenv("SANDS_PYTHON");
	double start_ms;
	int server_count;

	if (python == NULL || argument_count < 5 ||
	    argument_count > 4 + MOST_TASKS) {
		puts("usage: SANDS_PYTHON=... serve_agents WORKER_DIRECTORY "
		     "AGENT_COUNT SERVER_COUNT TASK_DIRECTORY...");
		return 1;
	}
	agent_count = atoi(arguments[2]);
	server_count = atoi(arguments[3]);
	if (agent_count < 1 || server_count < 1 ||
	    server_count > MOST_SERVERS) {
		puts("there must be an agent, and 1 to 128 servers");
		return 1;
	}
	box_init();
	if (!prepare_tasks(python, arguments[1], arguments + 4,
			   argument_count - 4))
		return 1;
	make_agents();
	start_ms = now_ms();
	serve_with(server_count);
	report(now_ms() - start_ms);
	printf("all agents together: %zu MB of pages in snapshots, "
	       "%zu MB with all that is kept about them\n",
	       box_stored_size() / (1024 * 1024),
	       box_shared_size() / (1024 * 1024));
	return 0;
}
