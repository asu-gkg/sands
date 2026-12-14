/*
 * channel.h - exchanging lines of text with a program in the box
 *
 * A program in the box and the code outside it can talk through named
 * pipes (see fs.h): one side writes a line into a pipe, the other reads
 * it out. These are for the outside. They name a pipe by its path in the
 * box's file system.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* whether the program in the box has made a named pipe at @pipe_path yet */
bool channel_exists(const char *pipe_path);

/* writes @line and a line end into the pipe; the program reads it later */
void channel_send_line(const char *pipe_path, const char *line);

/*
 * Runs the box until the program has written a whole line into the pipe,
 * and stores it in the @size bytes at @line, without its line end. Returns
 * false if the box stopped before a line came.
 */
bool channel_receive_line(const char *pipe_path, char *line, size_t size);
