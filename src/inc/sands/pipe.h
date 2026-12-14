/*
 * pipe.h - pipes: what one program writes in, another reads out
 *
 * A pipe holds a limited amount of bytes on their way from its writers to
 * its readers. A reader that finds it empty sleeps until something is
 * written; a writer that finds it full sleeps until something is read.
 *
 * The pipe counts its readers and writers. When the last writer is gone, a
 * reader that has drained the pipe is told there is no more to come. When
 * the last reader is gone, writing fails.
 *
 * Pipes live in the box's memory and are committed and checked out with it.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* how many bytes of the box's memory the pipes need for their bookkeeping */
size_t pipe_area_size(void);
/* tells the pipes where that memory is; it must start out as all zeroes */
void pipe_area_init(void *memory);

/* makes a pipe with one reader and one writer; returns its number or -ENFILE */
int pipe_create(void);

/* another reader or writer joins; one of them leaves */
void pipe_add_reader(int pipe);
void pipe_add_writer(int pipe);
void pipe_drop_reader(int pipe);
void pipe_drop_writer(int pipe);

/* whether a read, or a write, would get somewhere without sleeping */
bool pipe_can_read(int pipe);
bool pipe_can_write(int pipe);

/*
 * The same two without sleeping, also for code outside the box's threads:
 * they do what can be done at once. Both return how many bytes they moved;
 * -EAGAIN if that would be none because the pipe is empty, or full; and 0
 * or -EPIPE as the two below.
 */
long pipe_take(int pipe, void *buffer, size_t count);
long pipe_put(int pipe, const void *buffer, size_t count);

/*
 * Takes up to @count bytes out of the pipe, sleeping while it is empty.
 * Returns how many, or 0 once it is empty and has no writer left.
 */
long pipe_read(int pipe, void *buffer, size_t count);
/*
 * Puts @count bytes into the pipe, sleeping while it is full. Returns
 * @count, or -EPIPE if the pipe has no reader left.
 */
long pipe_write(int pipe, const void *buffer, size_t count);
