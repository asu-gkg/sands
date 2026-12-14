/*
 * shell.h - a toy shell: runs one command line on the box's file system
 */

#pragma once

/* the most a single command can print, including the final '\0' */
#define SHELL_OUTPUT_SIZE	1024

/* knows: ls, cat NAME, rm NAME, echo TEXT > NAME */
void shell_run_command(const char *command, char *output);
