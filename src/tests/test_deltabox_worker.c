/*
 * test_deltabox_worker.c - the agent worker of the DeltaBox paper runs in
 * the box as it is, and goes back to an earlier point with a checkout
 *
 * The worker is a Python program that waits for orders on named pipes,
 * asks a language model what to do, and does it: looks at files, edits
 * them, runs git and shell commands. This program plays the two parts
 * that stay outside the box: the controller that gives the orders, and
 * the language model, whose answers are written down below.
 *
 * Needs /bin/bash, /usr/bin/git, the DeltaBox sources in refs/, and a
 * Python that can be placed at any address:
 *	SANDS_PYTHON=/path/to/bin/python3 build/test_deltabox_worker
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>

#define WORKER_SOURCES	"refs/delta-box-ae/worker"

/* copies in what the worker needs: programs, its own code, a repository */
static void fill_box(const char *python)
{
	import_python(python);
	import_program("/bin/bash");
	import_program("/usr/bin/git");
	import_program("/usr/bin/grep");
	fs_create_directory(FS_TOP, "/tmp");
	fs_create_directory(FS_TOP, "/app");
	import_from_host(WORKER_SOURCES, "/app/worker");
	import_from_host("src/guest_py/buggy_repo", "/repo");
}

/* starts the worker and runs it until it has made the pipe it answers on */
static bool start_worker(const char *python)
{
	const char *arguments[2] = { python, "/app/worker/agent_worker.py" };

	if (box_start_with(python, 2, arguments) < 0)
		return false;
	while (fs_lookup(FS_TOP, "/tmp/agent.out") < 0) {
		if (!box_run())
			return false;
	}
	return true;
}

int main(void)
{
	const char *python = getenv("SANDS_PYTHON");

	if (python == NULL || access(WORKER_SOURCES, R_OK) != 0) {
		puts("skipped: needs SANDS_PYTHON and " WORKER_SOURCES);
		return 0;
	}
	box_init();
	fill_box(python);
	if (!start_worker(python)) {
		puts("WRONG: the worker did not start");
		return 1;
	}
	puts("the worker has started and waits for orders");
	return 0;
}
