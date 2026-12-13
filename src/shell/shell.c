/*
 * shell.c - a toy shell: each command reads or changes the file system
 */

#include <stdio.h>
#include <string.h>

#include <sands/shell.h>

/* if @command starts with @word, returns what comes after it; else NULL */
static const char *arguments_after(const char *command, const char *word)
{
	size_t word_length = strlen(word);

	if (strncmp(command, word, word_length) != 0)
		return NULL;
	return command + word_length;
}

/* cat NAME - prints the text of the file NAME */
static void run_cat(struct filesystem *fs, const char *name, char *output)
{
	const char *text = fs_read(fs, name);

	if (text == NULL)
		snprintf(output, SHELL_OUTPUT_SIZE,
			 "cat: %s: no such file\n", name);
	else
		snprintf(output, SHELL_OUTPUT_SIZE, "%s\n", text);
}

/* ls - prints the name of every file, one per line */
static void run_ls(struct filesystem *fs, char *output)
{
	const char *name;
	int i;

	/* all the names together are far shorter than SHELL_OUTPUT_SIZE */
	for (i = 0; i < FS_MAX_FILES; i++) {
		name = fs_name_at(fs, i);
		if (name == NULL)
			continue;
		strcat(output, name);
		strcat(output, "\n");
	}
}

/* rm NAME - deletes the file NAME */
static void run_rm(struct filesystem *fs, const char *name, char *output)
{
	if (!fs_remove(fs, name))
		snprintf(output, SHELL_OUTPUT_SIZE,
			 "rm: %s: no such file\n", name);
}

/**
 * shell_run_command - runs one command line
 * @fs: the file system the command works on
 * @command: the command line, for example "cat notes.txt"
 * @output: receives what the command prints; SHELL_OUTPUT_SIZE bytes
 */
void shell_run_command(struct filesystem *fs, const char *command,
		       char *output)
{
	const char *arguments;

	output[0] = '\0';

	if (strcmp(command, "ls") == 0) {
		run_ls(fs, output);
		return;
	}

	arguments = arguments_after(command, "cat ");
	if (arguments != NULL) {
		run_cat(fs, arguments, output);
		return;
	}

	arguments = arguments_after(command, "rm ");
	if (arguments != NULL) {
		run_rm(fs, arguments, output);
		return;
	}

	snprintf(output, SHELL_OUTPUT_SIZE, "%s: command not found\n", command);
}
