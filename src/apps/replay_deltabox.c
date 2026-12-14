/*
 * replay_deltabox.c - replays a recorded agent run of the DeltaBox paper
 *
 * The paper's data records, for each task, what one agent run did: the
 * actions of each step, a checkpoint after it, and now and then a restore
 * of an earlier checkpoint. This program does the same run in a box, with
 * DeltaBox's own replay worker doing the actions, a commit for each
 * checkpoint and a checkout for each restore, and times them.
 *
 * Usage, from the top directory of the project:
 *	SANDS_PYTHON=/path/to/bin/python3 build/replay_deltabox \
 *		WORKER_DIRECTORY REPOSITORY SCHEDULE
 *
 * WORKER_DIRECTORY is replay/guest of the DeltaBox sources, REPOSITORY the
 * task's source tree, and SCHEDULE comes from tools/deltabox/make_schedule.py.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <sands/box.h>
#include <sands/channel.h>
#include <sands/fs.h>
#include <sands/import.h>

/* the named pipes on which the worker takes orders and answers them */
#define ORDERS		"/tmp/agent.in"
#define ANSWERS		"/tmp/agent.out"
#define LINE_SIZE	(1024 * 1024)

static char answer[LINE_SIZE];

/* a checkpoint of the recorded run, and the snapshot that stands for it */
#define ID_SIZE			32
#define MOST_CHECKPOINTS	1024
struct checkpoint {
	char		id[ID_SIZE];
	struct snap	*snap;
};
static struct checkpoint checkpoints[MOST_CHECKPOINTS];
static int checkpoint_count;

/* the clock, in milliseconds, for timing a commit or a checkout */
static double now_ms(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 1000.0 + now.tv_nsec / 1000000.0;
}

/* sends the worker an order and waits for its answer; true if all is well */
static bool order_worker(const char *order)
{
	channel_send_line(ORDERS, order);
	if (!channel_receive_line(ANSWERS, answer, LINE_SIZE)) {
		puts("the worker stopped");
		exit(1);
	}
	return strstr(answer, "\"ok\": true") != NULL;
}

/* one step of the run: the worker does its actions, then comes a commit */
static double do_checkpoint(const char *id, const char *order)
{
	struct checkpoint *checkpoint = &checkpoints[checkpoint_count];
	double start;

	if (!order_worker(order))
		printf("WRONG: step %s failed: %.300s\n", id, answer);
	start = now_ms();
	checkpoint->snap = box_commit();
	snprintf(checkpoint->id, ID_SIZE, "%s", id);
	checkpoint_count = checkpoint_count + 1;
	return now_ms() - start;
}

/* goes back to the checkpoint named @id with a checkout */
static double do_restore(const char *id)
{
	double start = now_ms();
	int index;

	for (index = 0; index < checkpoint_count; index++) {
		if (strcmp(checkpoints[index].id, id) == 0) {
			box_checkout(checkpoints[index].snap);
			return now_ms() - start;
		}
	}
	printf("WRONG: the schedule restores %s, which was never made\n", id);
	exit(1);
}

/*
 * Does every line of the schedule: "C <id> <order>" is a step with its
 * checkpoint, "R <id>" a restore. Prints the time each one took and, at
 * the end, the averages.
 */
static void replay(FILE *schedule)
{
	static char line[LINE_SIZE];
	double commit_ms = 0, checkout_ms = 0, took_ms;
	int commit_count = 0, checkout_count = 0;
	char *id, *order;

	while (fgets(line, LINE_SIZE, schedule) != NULL) {
		line[strcspn(line, "\n")] = '\0';
		id = line + 2;
		if (line[0] == 'R') {
			took_ms = do_restore(id);
			checkout_ms = checkout_ms + took_ms;
			checkout_count = checkout_count + 1;
			printf("restore    %s: %6.2f ms\n", id, took_ms);
			continue;
		}
		order = strchr(id, ' ');
		*order = '\0';
		took_ms = do_checkpoint(id, order + 1);
		commit_ms = commit_ms + took_ms;
		commit_count = commit_count + 1;
		printf("checkpoint %s: %6.2f ms\n", id, took_ms);
	}
	printf("%d checkpoints, %.2f ms each on average\n", commit_count,
	       commit_ms / commit_count);
	printf("%d restores, %.2f ms each on average\n", checkout_count,
	       checkout_ms / checkout_count);
}

/* copies in the worker, the task's repository, and the programs they use */
static void fill_box(const char *python, const char *worker_directory,
		     const char *repository)
{
	import_python(python);
	import_program("/bin/bash");
	import_program("/usr/bin/git");
	import_program("/usr/bin/grep");
	fs_create_directory(FS_TOP, "/tmp");
	if (import_from_host(worker_directory, "/app") < 0 ||
	    import_from_host(repository, "/testbed") < 0) {
		puts("could not copy the worker or the repository in");
		exit(1);
	}
}

int main(int argument_count, char **arguments)
{
	const char *python = getenv("SANDS_PYTHON");
	const char *worker_arguments[2] = { python, "/app/agent.py" };
	FILE *schedule;

	if (python == NULL || argument_count != 4) {
		puts("usage: SANDS_PYTHON=... replay_deltabox "
		     "WORKER_DIRECTORY REPOSITORY SCHEDULE");
		return 1;
	}
	box_init();
	fill_box(python, arguments[1], arguments[2]);
	box_start_with(python, 2, worker_arguments);
	while (!channel_exists(ANSWERS) && box_run())
		;
	/* the worker reads the repository's sources before the run starts */
	if (!order_worker("{\"ctrl\": \"worker_index_build\", "
			  "\"ctrl_id\": \"index\", \"root\": \"/testbed\"}")) {
		printf("the worker could not read the repository: %s\n", answer);
		return 1;
	}
	schedule = fopen(arguments[3], "r");
	if (schedule == NULL) {
		printf("cannot open %s\n", arguments[3]);
		return 1;
	}
	replay(schedule);
	printf("the box holds %zu MB of snapshots\n",
	       box_stored_size() / (1024 * 1024));
	return 0;
}
