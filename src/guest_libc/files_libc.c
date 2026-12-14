/*
 * files_libc.c - an ordinary C program that works with files
 *
 * It makes a directory, writes a file in it, reads the file back, pauses,
 * and then deletes the file. Nothing in it knows about the box.
 */

#include <sched.h>
#include <stdio.h>
#include <sys/stat.h>

#define PATH	"/work/notes.txt"

static void show_file(void)
{
	char line[100];
	FILE *file = fopen(PATH, "r");

	if (file == NULL) {
		printf("  program: cannot open %s\n", PATH);
		return;
	}
	while (fgets(line, sizeof(line), file) != NULL)
		printf("  program: read \"%.*s\"\n",
		       (int)__builtin_strlen(line) - 1, line);
	fclose(file);
}

int main(void)
{
	FILE *file;

	mkdir("/work", 0755);
	file = fopen(PATH, "w");
	fprintf(file, "first line\n");
	fclose(file);

	file = fopen(PATH, "a");
	fprintf(file, "second line, appended\n");
	fclose(file);
	show_file();
	fflush(stdout);
	sched_yield();

	remove(PATH);
	printf("  program: deleted the file\n");
	show_file();
	fflush(stdout);
	sched_yield();
	return 0;
}
