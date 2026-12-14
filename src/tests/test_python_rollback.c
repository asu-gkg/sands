/*
 * test_python_rollback.c - an unmodified Python interpreter runs a script in
 * the box, and is committed and checked out while it runs
 *
 * Needs a Python whose executable can be placed at any address (most that
 * are installed by a package manager for one user are; a Linux system's own
 * often is not). Name it in the environment, from the top directory:
 *	SANDS_PYTHON=/path/to/bin/python3 build/test_python_rollback
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>

static const char script[] =
	"import os\n"
	"squares = []\n"
	"step = 0\n"
	"while True:\n"
	"    step += 1\n"
	"    squares.append(step * step)\n"
	"    with open('/log.txt', 'a') as log:\n"
	"        log.write(f'step {step}\\n')\n"
	"    lines = len(open('/log.txt').read().splitlines())\n"
	"    print(f'  python: step {step}, squares {squares},'\n"
	"          f' log has {lines} lines', flush=True)\n"
	"    os.sched_yield()\n";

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

int main(void)
{
	const char *python = getenv("SANDS_PYTHON");
	const char *arguments[2] = { python, "/loop.py" };
	char library[1024];
	struct snap *snap_after_two;

	if (python == NULL) {
		puts("skipped: set SANDS_PYTHON to a Python executable");
		return 0;
	}
	box_init();
	find_standard_library(python, library, sizeof(library));
	import_program(python);
	import_at_same_path(library);
	fs_write_at(fs_create_file(FS_TOP, "/loop.py"), script,
		    strlen(script), 0);

	if (box_start_with(python, 2, arguments) < 0) {
		printf("could not start %s\n", python);
		return 1;
	}
	box_run();
	box_run();
	puts("commit");
	snap_after_two = box_commit();
	box_run();
	box_run();
	puts("checkout");
	box_checkout(snap_after_two);
	box_run();
	return 0;
}
