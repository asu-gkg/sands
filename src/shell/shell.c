/*
 * shell.c - a toy shell: each command reads or changes the file system
 */

#include <stdio.h>
#include <string.h>

#include <sands/fs.h>
#include <sands/shell.h>

/* if @command starts with @word, returns what comes after it; else NULL */
static const char *arguments_after(const char *command, const char *word)
{
	size_t word_length = strlen(word);

	if (strncmp(command, word, word_length) != 0)
		return NULL;
	return command + word_length;
}

/* cat NAME - prints the content of the file NAME */
static void run_cat(const char *name, char *output)
{
	int number = fs_lookup(FS_TOP, name);
	long length;

	if (number < 0) {
		snprintf(output, SHELL_OUTPUT_SIZE,
			 "cat: %s: no such file\n", name);
		return;
	}
	/* leave room for the line end and the final '\0' */
	length = fs_read_at(number, output, SHELL_OUTPUT_SIZE - 2, 0);
	if (length < 0)
		length = 0;
	strcpy(output + length, "\n");
}

/* ls - prints the name of every file in the top directory, one per line */
static void run_ls(char *output)
{
	char name[FS_NAME_SIZE];
	size_t position = 0;

	/* stop early rather than overflow @output */
	while (fs_next_entry(FS_TOP, &position, name) > 0 &&
	       strlen(output) + FS_NAME_SIZE + 1 < SHELL_OUTPUT_SIZE) {
		strcat(output, name);
		strcat(output, "\n");
	}
}

/* rm NAME - deletes the file NAME */
static void run_rm(const char *name, char *output)
{
	if (fs_delete(FS_TOP, name) < 0)
		snprintf(output, SHELL_OUTPUT_SIZE,
			 "rm: %s: no such file\n", name);
}

/* echo TEXT > NAME - makes TEXT the content of the file NAME */
static void run_echo(const char *arguments, char *output)
{
	const char *arrow = strstr(arguments, " > ");
	const char *name;
	int number;

	if (arrow == NULL) {
		snprintf(output, SHELL_OUTPUT_SIZE,
			 "usage: echo TEXT > NAME\n");
		return;
	}

	/* TEXT is everything before the arrow, NAME is everything after */
	name = arrow + strlen(" > ");
	number = fs_lookup(FS_TOP, name);
	if (number < 0)
		number = fs_create_file(FS_TOP, name);
	if (number < 0 || fs_set_size(number, 0) < 0) {
		snprintf(output, SHELL_OUTPUT_SIZE,
			 "echo: cannot write %s\n", name);
		return;
	}
	fs_write_at(number, arguments, arrow - arguments, 0);
}

/**
 * shell_run_command - runs one command line on the box's file system
 * @command: the command line, for example "cat notes.txt"
 * @output: receives what the command prints; SHELL_OUTPUT_SIZE bytes
 */
void shell_run_command(const char *command, char *output)
{
	const char *arguments;

	output[0] = '\0';

	if (strcmp(command, "ls") == 0) {
		run_ls(output);
		return;
	}

	arguments = arguments_after(command, "cat ");
	if (arguments != NULL) {
		run_cat(arguments, output);
		return;
	}

	arguments = arguments_after(command, "echo ");
	if (arguments != NULL) {
		run_echo(arguments, output);
		return;
	}

	arguments = arguments_after(command, "rm ");
	if (arguments != NULL) {
		run_rm(arguments, output);
		return;
	}

	snprintf(output, SHELL_OUTPUT_SIZE, "%s: command not found\n", command);
}
