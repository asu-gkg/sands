/*
 * dirs_libc.c - an ordinary C program that moves around in directories
 *
 * It changes directory, uses paths relative to where it is, renames a file
 * and lists a directory. Nothing in it knows about the box.
 */

#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_file(const char *path, const char *text)
{
	FILE *file = fopen(path, "w");

	fputs(text, file);
	fclose(file);
}

static void list_directory(const char *path)
{
	DIR *directory = opendir(path);
	struct dirent *entry;

	printf("  program: %s holds:", path);
	while ((entry = readdir(directory)) != NULL)
		printf(" %s", entry->d_name);
	printf("\n");
	closedir(directory);
}

int main(void)
{
	char where[100];

	mkdir("/src", 0755);
	mkdir("/src/lib", 0755);
	chdir("/src");
	printf("  program: now in %s\n", getcwd(where, sizeof(where)));

	write_file("draft.c", "int main(void) { return 0; }\n");
	write_file("lib/util.c", "/* helpers */\n");
	rename("draft.c", "main.c");
	list_directory(".");

	chdir("lib");
	printf("  program: now in %s\n", getcwd(where, sizeof(where)));
	list_directory(".");
	list_directory("..");
	return 0;
}
