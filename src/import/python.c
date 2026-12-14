/*
 * python.c - copying a Python from the real machine into the box
 */

#include <stdio.h>

#include <sands/import.h>

#define PATH_SIZE	1024

/* asks the Python on the machine where its standard library is */
static void find_standard_library(const char *python, char *path)
{
	char command[PATH_SIZE + 200];
	FILE *answer;

	snprintf(command, sizeof(command), "%s -c \"import sysconfig; "
		 "print(sysconfig.get_path('stdlib'), end='')\"", python);
	path[0] = '\0';
	answer = popen(command, "r");
	if (answer != NULL && fgets(path, PATH_SIZE, answer) == NULL)
		path[0] = '\0';
	if (answer != NULL)
		pclose(answer);
}

int import_python(const char *python)
{
	char library[PATH_SIZE];
	int result = import_program(python);

	if (result < 0)
		return result;
	find_standard_library(python, library);
	return import_at_same_path(library);
}
