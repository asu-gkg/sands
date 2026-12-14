/*
 * test_agent.c - one round of a small coding agent: try a fix, run the
 * test, and when it fails go back and try another fix
 *
 * Inside the box a Python worker edits a file, asks git what changed and
 * runs a test, each by starting another program. Outside, this program
 * plays the agent: it decides what to try, and commits and checks out.
 *
 * Needs /usr/bin/git and a Python that can be placed at any address:
 *	SANDS_PYTHON=/path/to/bin/python3 build/test_agent
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>

/* asks the Python on the machine where its standard library is */
static void find_standard_library(const char *python, char *path, int size)
{
	char command[1200];
	FILE *answer;

	snprintf(command, sizeof(command), "%s -c \"import sysconfig; "
		 "print(sysconfig.get_path('stdlib'), end='')\"", python);
	path[0] = '\0';
	answer = popen(command, "r");
	if (answer != NULL && fgets(path, size, answer) == NULL)
		path[0] = '\0';
	if (answer != NULL)
		pclose(answer);
}

/* runs the box until the worker says it is waiting for the agent */
static void let_worker_finish(void)
{
	while (fs_lookup(FS_TOP, "/result") < 0 && box_run())
		;
}

/* the agent's decision: writes it where the worker looks, and lets it act */
static void try_change(const char *old_text, const char *new_text)
{
	char action[200];
	int file;

	fs_delete(FS_TOP, "/result");
	file = fs_create_file(FS_TOP, "/action");
	snprintf(action, sizeof(action), "%s|%s", old_text, new_text);
	fs_write_at(file, action, strlen(action), 0);
	let_worker_finish();
}

int main(void)
{
	const char *python = getenv("SANDS_PYTHON");
	const char *arguments[2] = { python, "/agent_worker.py" };
	struct snap *snap_before_fix;
	char library[1024];

	if (python == NULL) {
		puts("skipped: set SANDS_PYTHON to a Python executable");
		return 0;
	}
	box_init();
	find_standard_library(python, library, sizeof(library));
	import_program(python);
	import_at_same_path(library);
	import_program("/usr/bin/git");
	box_import("src/guest_py/agent_worker.py", "/agent_worker.py");

	if (box_start_with(python, 2, arguments) < 0) {
		printf("could not start %s\n", python);
		return 1;
	}
	let_worker_finish();
	snap_before_fix = box_commit();
	puts("agent: committed; trying to multiply instead");
	try_change("a - b", "a * b");

	puts("agent: that failed; checking out and trying to add instead");
	box_checkout(snap_before_fix);
	try_change("a - b", "a + b");
	return 0;
}
