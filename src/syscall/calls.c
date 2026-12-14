/*
 * calls.c - what each system call does for a program in the box
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <sands/thread.h>

#include "calls.h"

/* write: the program prints @length bytes; only the terminal is supported */
static long handle_write(long file, const void *bytes, long length)
{
	if (file != STDOUT_FILENO && file != STDERR_FILENO)
		return -EBADF;	/* "that is not an open file" */

	/* first print what we ourselves still hold back, to keep the order */
	fflush(NULL);
	return write(file, bytes, length);
}

/* calls_handle - performs system call @number for the calling thread */
long calls_handle(long number, const long *arguments)
{
	switch (number) {
	case SYS_write:
		return handle_write(arguments[0], (const void *)arguments[1],
				    arguments[2]);
	case SYS_sched_yield:
		/* the program lets others run; it resumes here later */
		thread_yield();
		return 0;
	case SYS_exit:
	case SYS_exit_group:
		/* the program is done; this does not return */
		thread_exit();
		return 0;
	default:
		fprintf(stderr, "box: system call %ld is not supported\n",
			number);
		return -ENOSYS;	/* "there is no such system call" */
	}
}
