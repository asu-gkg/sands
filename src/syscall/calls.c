/*
 * calls.c - what each system call does for a program in the box
 */

#define _GNU_SOURCE
#include <errno.h>
#include <asm/prctl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <sands/process.h>
#include <sands/thread.h>

#include "calls.h"

/* has Linux itself perform the call, and returns the result or the error */
static long pass_to_linux(long number, const long *arguments)
{
	long result = syscall(number, arguments[0], arguments[1], arguments[2],
			      arguments[3], arguments[4], arguments[5]);

	if (result == -1)
		return -errno;
	return result;
}

/* for calls on an open file: only the terminal's three files exist so far */
static long pass_terminal_call(long number, const long *arguments)
{
	long file = arguments[0];

	if (file < STDIN_FILENO || file > STDERR_FILENO)
		return -EBADF;	/* "that is not an open file" */

	/* first print what we ourselves still hold back, to keep the order */
	fflush(NULL);
	return pass_to_linux(number, arguments);
}

/* newfstatat: with an empty path it means the open file, else the path */
static long handle_newfstatat(int descriptor, const char *path,
			      struct stat *description)
{
	if (path[0] == '\0')
		return call_describe_open(descriptor, description);
	return call_describe_path(path, description);
}

/* mmap: we only give out fresh memory that is not tied to a file */
static long handle_mmap(size_t size, int flags)
{
	void *memory;

	if (!(flags & MAP_ANONYMOUS))
		return -ENODEV;	/* "that cannot be mapped" */
	memory = process_map_memory(size);
	if (memory == NULL)
		return -ENOMEM;	/* "out of memory" */
	return (long)memory;
}

/* arch_prctl: the only request we know is "set my FS register" */
static long handle_arch_prctl(long request, unsigned long address)
{
	if (request != ARCH_SET_FS)
		return -EINVAL;	/* "that argument makes no sense" */
	/* the trap handler puts it in the register when the call returns */
	thread_set_fs_base(address);
	return 0;
}

/* calls_handle - performs system call @number for the calling thread */
long calls_handle(long number, const long *arguments)
{
	switch (number) {
	/* calls on files go to the box's own file system */
	case SYS_open:
		return call_open((const char *)arguments[0], arguments[1]);
	case SYS_openat:
		/* the first argument, a directory to start from, is ignored */
		return call_open((const char *)arguments[1], arguments[2]);
	case SYS_close:
		return call_close(arguments[0]);
	case SYS_read:
		return call_read(arguments[0], (void *)arguments[1],
				 arguments[2]);
	case SYS_write:
		return call_write(arguments[0], (const void *)arguments[1],
				  arguments[2]);

	case SYS_lseek:
		return call_seek(arguments[0], arguments[1], arguments[2]);
	case SYS_fstat:
		return call_describe_open(arguments[0], (void *)arguments[1]);
	case SYS_stat:
	case SYS_lstat:
		return call_describe_path((const char *)arguments[0],
					  (void *)arguments[1]);
	case SYS_newfstatat:
		return handle_newfstatat(arguments[0],
					 (const char *)arguments[1],
					 (void *)arguments[2]);
	case SYS_unlink:
	case SYS_rmdir:
		return call_delete((const char *)arguments[0]);
	case SYS_unlinkat:
		return call_delete((const char *)arguments[1]);
	case SYS_mkdir:
		return call_make_directory((const char *)arguments[0]);
	case SYS_mkdirat:
		return call_make_directory((const char *)arguments[1]);
	case SYS_chdir:
		return call_change_directory((const char *)arguments[0]);
	case SYS_pipe:
	case SYS_pipe2:
		return call_make_pipe((int *)arguments[0]);
	case SYS_dup:
		return call_duplicate(arguments[0], -1);
	case SYS_dup2:
	case SYS_dup3:
		return call_duplicate(arguments[0], arguments[1]);
	case SYS_rename:
		return call_rename((const char *)arguments[0],
				   (const char *)arguments[1]);
	case SYS_renameat:
	case SYS_renameat2:
		return call_rename((const char *)arguments[1],
				   (const char *)arguments[3]);
	case SYS_getdents64:
		return call_list_directory(arguments[0], (char *)arguments[1],
					   arguments[2]);
	case SYS_getcwd:
		return call_current_directory((char *)arguments[0],
					      arguments[1]);

	/* other calls on the terminal are done by Linux */
	case SYS_writev:
	case SYS_ioctl:
		return pass_terminal_call(number, arguments);

	/* calls that do not touch the box's state are done by Linux too */
	case SYS_getrandom:
	case SYS_prlimit64:
	case SYS_uname:
	case SYS_clock_gettime:
		return pass_to_linux(number, arguments);

	/* calls about the program's own memory and threads are ours */
	case SYS_brk:
		return (long)process_move_heap_end((void *)arguments[0]);
	case SYS_mmap:
		return handle_mmap(arguments[1], arguments[3]);
	case SYS_munmap:
		process_unmap_memory((void *)arguments[0], arguments[1]);
		return 0;
	case SYS_arch_prctl:
		return handle_arch_prctl(arguments[0], arguments[1]);
	case SYS_set_tid_address:
		return 1;	/* the id of the calling thread: always 1 */
	case SYS_set_robust_list:
	case SYS_mprotect:
		return 0;	/* nothing to do, and that is fine */
	case SYS_readlinkat:
		return -ENOENT;	/* "no such file": there are no files yet */
	case SYS_rseq:
		return -ENOSYS;	/* an optional feature that we do not offer */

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
