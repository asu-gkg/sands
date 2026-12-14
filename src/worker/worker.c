/*
 * worker.c - the replay worker of the DeltaBox paper, run in the box
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sands/box.h>
#include <sands/channel.h>
#include <sands/fs.h>
#include <sands/import.h>
#include <sands/worker.h>

/* the named pipes on which the worker takes orders and answers them */
#define ORDERS		"/tmp/agent.in"
#define ANSWERS		"/tmp/agent.out"
/* where the worker's code and the task's repository are in the box */
#define WORKER_PROGRAM	"/app/agent.py"
#define REPOSITORY	"/testbed"

bool worker_import(const char *python, const char *worker_directory)
{
	if (import_python(python) < 0)
		return false;
	import_program("/bin/bash");
	import_program("/usr/bin/git");
	import_program("/usr/bin/grep");
	fs_create_directory(FS_TOP, "/tmp");
	return import_from_host(worker_directory, "/app") >= 0;
}

bool worker_start(const char *python, const char *repository)
{
	static char answer[WORKER_ANSWER_SIZE];
	const char *arguments[2] = { python, WORKER_PROGRAM };

	if (import_from_host(repository, REPOSITORY) < 0)
		return false;
	if (box_start_with(python, 2, arguments) < 0)
		return false;
	/* the worker makes its pipes first thing; then it can take orders */
	while (!channel_exists(ANSWERS)) {
		if (!box_run())
			return false;
	}
	return worker_order("{\"ctrl\": \"worker_index_build\", "
			    "\"ctrl_id\": \"index\", "
			    "\"root\": \"" REPOSITORY "\"}", answer);
}

bool worker_order(const char *order, char *answer)
{
	channel_send_line(ORDERS, order);
	if (!channel_receive_line(ANSWERS, answer, WORKER_ANSWER_SIZE)) {
		puts("the worker stopped");
		exit(1);
	}
	return strstr(answer, "\"ok\": true") != NULL;
}
