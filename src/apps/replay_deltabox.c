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

#include <sands/box.h>
#include <sands/channel.h>
#include <sands/fs.h>
#include <sands/import.h>

/* the named pipes on which the worker takes orders and answers them */
#define ORDERS		"/tmp/agent.in"
#define ANSWERS		"/tmp/agent.out"
#define LINE_SIZE	(1024 * 1024)

static char answer[LINE_SIZE];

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

/* copies in the worker, the task's repository, and the programs they use */
static void fill_box(const char *python, const char *worker_directory,
		     const char *repository)
{
	import_python(python);
	import_program("/bin/bash");
	import_program("/usr/bin/git");
	import_program("/usr/bin/grep");
	fs_create_directory(FS_TOP, "/tmp");
	import_from_host(worker_directory, "/app");
	import_from_host(repository, "/testbed");
}

int main(int argument_count, char **arguments)
{
	const char *python = getenv("SANDS_PYTHON");
	const char *worker_arguments[2] = { python, "/app/agent.py" };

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
	puts("the worker has read the repository");
	return 0;
}
