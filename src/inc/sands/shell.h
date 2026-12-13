/*
 * shell.h - a toy shell: runs one command line against a file system
 */

#pragma once

#include <sands/fs.h>

/* the most a single command can print, including the final '\0' */
#define SHELL_OUTPUT_SIZE	1024

void shell_run_command(struct filesystem *fs, const char *command,
		       char *output);
