/*
 * serve_agents.c - one box serves many agents, each only while it acts
 *
 * An agent spends nearly all its time waiting for its language model. Here
 * an agent holds no box while it waits: its state is a snapshot. When the
 * model's answer arrives the box is checked out to that snapshot, does the
 * agent's next step, and is committed again. Then another agent has it.
 *
 * Every agent replays the same recorded run of the DeltaBox paper, with
 * the waits for the model that were recorded. All start from one snapshot
 * of the prepared worker.
 *
 * Usage, from the top directory of the project:
 *	SANDS_PYTHON=/path/to/bin/python3 build/serve_agents \
 *		WORKER_DIRECTORY REPOSITORY SCHEDULE AGENT_COUNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static struct step steps[MOST_STEPS];
static int step_count;

/* the step that made the checkpoint called @id */
static int step_with_id(const char *id)
{
	int number;

	for (number = 0; number < step_count; number++) {
		if (!steps[number].is_restore &&
		    strcmp(steps[number].id, id) == 0)
			return number;
	}
	printf("the schedule restores %s, which was never made\n", id);
	exit(1);
}

/* reads the schedule: see tools/deltabox/make_schedule.py for its lines */
static void load_schedule(FILE *schedule)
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
		step = &steps[step_count];
		step->is_restore = line[0] == 'R';
		rest = strchr(line + 2, ' ');
		if (rest != NULL) {
			*rest = '\0';
			step->order = strdup(rest + 1);
		}
		strncpy(step->id, line + 2, ID_SIZE - 1);
		if (step->is_restore)
			step->target = step_with_id(step->id);
		step->wait_ms = wait_ms;
		wait_ms = 0;
		step_count = step_count + 1;
	}
}

int main(int argument_count, char **arguments)
{
	FILE *schedule;

	if (argument_count != 5) {
		puts("usage: serve_agents WORKER_DIRECTORY REPOSITORY "
		     "SCHEDULE AGENT_COUNT");
		return 1;
	}
	schedule = fopen(arguments[3], "r");
	if (schedule == NULL) {
		printf("cannot open %s\n", arguments[3]);
		return 1;
	}
	load_schedule(schedule);
	printf("the recorded run has %d steps\n", step_count);
	return 0;
}
