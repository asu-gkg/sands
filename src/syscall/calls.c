/*
 * calls.c - what each system call does for a program in the box
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <poll.h>
#include <sched.h>
#include <asm/prctl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <sands/fs.h>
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

/* clock_nanosleep: @time is a time to wake at, or a duration to sleep */
static long handle_clock_nanosleep(int clock, int flags,
				   const struct timespec *time)
{
	if (flags & TIMER_ABSTIME)
		return call_sleep_until(clock, time);
	return call_sleep_for(clock, time);
}

/*
 * prlimit: the one limit the box sets itself is how many files a process
 * may have open. Programs that close "every possible descriptor" count up
 * to it, so the true, small number saves them a long loop.
 */
static long handle_prlimit(const long *arguments)
{
	struct rlimit *old_limit = (struct rlimit *)arguments[3];

	if (arguments[1] != RLIMIT_NOFILE)
		return pass_to_linux(SYS_prlimit64, arguments);
	if (old_limit != NULL) {
		old_limit->rlim_cur = PROCESS_MOST_OPEN_FILES;
		old_limit->rlim_max = PROCESS_MOST_OPEN_FILES;
	}
	return 0;
}

/* newfstatat: with an empty path it means the open file, else the path */
static long handle_newfstatat(int descriptor, const char *path,
			      struct stat *description)
{
	if (path[0] == '\0')
		return call_describe_open(descriptor, description);
	return call_describe_path(path, description);
}

/*
 * mmap: gives the program memory, either fresh or at an address it names,
 * and either empty or filled with a stretch of an open file. The file's
 * bytes are copied: later changes to the memory do not reach the file.
 */
static long handle_mmap(const long *arguments)
{
	char *memory = (char *)arguments[0];
	size_t size = arguments[1];
	int flags = arguments[3];
	struct open_file *file = process_open_file(arguments[4]);
	size_t offset = arguments[5];

	if (flags & MAP_FIXED) {
		/* the program chose the place, inside memory it already has */
		memset(memory, 0, size);
	} else {
		memory = process_map_memory(size);
		if (memory == NULL)
			return -ENOMEM;	/* "out of memory" */
	}
	if (flags & MAP_ANONYMOUS)
		return (long)memory;

	if (file == NULL || file->kind != OPEN_FILE)
		return -EBADF;
	fs_read_at(file->number, memory, size, offset);
	return (long)memory;
}

/*
 * clone: makes a child process. Asked for one that shares the caller's
 * memory (as vfork does), that is what it gets. Asked for a copy of the
 * caller (as fork does), the child borrows the caller's memory too, but
 * the caller's memory is saved and put back. New threads are refused.
 */
static long handle_clone(unsigned long flags, unsigned long child_stack)
{
	if (flags & CLONE_THREAD)
		return -ENOSYS;
	if (flags & CLONE_VM)
		return call_spawn_child(child_stack, false);
	return call_spawn_child(child_stack, true);
}

/* close_range: closes every descriptor from @first to @last */
static long handle_close_range(unsigned int first, unsigned int last)
{
	unsigned int descriptor;

	for (descriptor = first; descriptor <= last &&
	     descriptor < PROCESS_MOST_OPEN_FILES; descriptor++)
		process_close(descriptor);
	return 0;
}

/*
 * futex: how threads of one program wait for each other. A program in the
 * box has a single thread, so there is never anyone to wake, and waiting
 * could never end: we say "the value changed, look again" instead.
 */
static long handle_futex(int request)
{
	int what = request & FUTEX_CMD_MASK;

	if (what == FUTEX_WAKE)
		return 0;	/* nobody was waiting */
	if (what == FUTEX_WAIT || what == FUTEX_WAIT_BITSET)
		return -EAGAIN;
	return -ENOSYS;
}

/* fcntl: of its many requests we do the duplications; the rest do nothing */
/* how many milliseconds a waiting time is; -1, "for ever", if there is none */
static int timeval_in_ms(const struct timeval *time)
{
	if (time == NULL)
		return -1;
	return time->tv_sec * 1000 + time->tv_usec / 1000;
}

static int timespec_in_ms(const struct timespec *time)
{
	if (time == NULL)
		return -1;
	return time->tv_sec * 1000 + time->tv_nsec / 1000000;
}

/* fcntl(F_SETFL): changes the flags, but not "opened to read or write" */
static void set_status_flags(struct open_file *file, int flags)
{
	int access = file->open_flags & O_ACCMODE;

	file->open_flags = access | (flags & ~O_ACCMODE);
}

static long handle_fcntl(int descriptor, int request, long argument)
{
	if (request == F_DUPFD || request == F_DUPFD_CLOEXEC)
		return call_duplicate_from(descriptor, argument);
	if (process_open_file(descriptor) == NULL)
		return -EBADF;
	if (request == F_SETFD)
		process_mark_close_on_exec(descriptor, argument & FD_CLOEXEC);
	if (request == F_GETFL)
		return process_open_file(descriptor)->open_flags;
	if (request == F_SETFL)
		set_status_flags(process_open_file(descriptor), argument);
	return 0;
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

	case SYS_ftruncate:
		return call_set_open_size(arguments[0], arguments[1]);
	case SYS_truncate:
		return call_set_size((const char *)arguments[0], arguments[1]);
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
	case SYS_pread64:
		return call_read_at(arguments[0], (void *)arguments[1],
				    arguments[2], arguments[3]);
	case SYS_access:
		return call_check_path((const char *)arguments[0]);
	case SYS_faccessat:
	case SYS_faccessat2:
		return call_check_path((const char *)arguments[1]);
	case SYS_mknod:
		return call_make_named_pipe((const char *)arguments[0],
					    arguments[1]);
	case SYS_mknodat:
		return call_make_named_pipe((const char *)arguments[1],
					    arguments[2]);
	case SYS_chmod:
		return call_set_mode((const char *)arguments[0], arguments[1]);
	case SYS_fchmodat:
		return call_set_mode((const char *)arguments[1], arguments[2]);
	case SYS_fchmod:
		return 0;	/* git does this to files it has just made */
	case SYS_pipe:
		return call_make_pipe((int *)arguments[0], 0);
	case SYS_pipe2:
		return call_make_pipe((int *)arguments[0], arguments[1]);
	case SYS_close_range:
		return handle_close_range(arguments[0], arguments[1]);

	/* calls that start, replace and collect programs */
	case SYS_vfork:
		return call_spawn_child(0, false);
	case SYS_fork:
		return call_spawn_child(0, true);
	case SYS_clone:
		return handle_clone(arguments[0], arguments[1]);
	case SYS_clone3:
		return -ENOSYS;	/* programs then fall back to clone */
	case SYS_execve:
		return call_execute((const char *)arguments[0],
				    (const char *const *)arguments[1],
				    (const char *const *)arguments[2]);
	case SYS_wait4:
		return call_wait((int *)arguments[1], arguments[2]);
	case SYS_getpid:
	case SYS_gettid:
		return process_self();
	case SYS_getppid:
		return process_parent();
	case SYS_kill:
		return call_kill(arguments[0], arguments[1]);
	case SYS_getpgrp:
	case SYS_getpgid:
	case SYS_setsid:
		return process_self();	/* each process is its own group */
	case SYS_setpgid:
	case SYS_fadvise64:
		return 0;	/* nothing to do, and that is fine */
	case SYS_getpeername:
		return -ENOTSOCK;	/* "not a socket": the box has none */
	case SYS_nanosleep:
		return call_sleep_for(CLOCK_MONOTONIC,
				      (const struct timespec *)arguments[0]);
	case SYS_clock_nanosleep:
		return handle_clock_nanosleep(arguments[0], arguments[1],
				(const struct timespec *)arguments[2]);
	case SYS_dup:
		return call_duplicate(arguments[0], -1);
	case SYS_dup2:
	case SYS_dup3:
		return call_duplicate(arguments[0], arguments[1]);
	case SYS_select:
		return call_select(arguments[0], (fd_set *)arguments[1],
				   (fd_set *)arguments[2],
				   (fd_set *)arguments[3],
				   timeval_in_ms((void *)arguments[4]));
	case SYS_pselect6:
		return call_select(arguments[0], (fd_set *)arguments[1],
				   (fd_set *)arguments[2],
				   (fd_set *)arguments[3],
				   timespec_in_ms((void *)arguments[4]));
	case SYS_ppoll:
		return call_poll((struct pollfd *)arguments[0], arguments[1],
				 timespec_in_ms((void *)arguments[2]));
	case SYS_poll:
		return call_poll((struct pollfd *)arguments[0], arguments[1],
				 arguments[2]);
	case SYS_fcntl:
		return handle_fcntl(arguments[0], arguments[1], arguments[2]);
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
		return handle_prlimit(arguments);
	case SYS_uname:
	case SYS_time:
	case SYS_gettimeofday:
	case SYS_clock_gettime:
		return pass_to_linux(number, arguments);

	/* calls about the program's own memory and threads are ours */
	case SYS_brk:
		return (long)process_move_heap_end((void *)arguments[0]);
	case SYS_mmap:
		return handle_mmap(arguments);
	case SYS_munmap:
		process_unmap_memory((void *)arguments[0], arguments[1]);
		return 0;
	case SYS_mremap:
		return -ENOMEM;	/* cannot be grown in place; programs cope */
	case SYS_futex:
		return handle_futex(arguments[1]);
	case SYS_arch_prctl:
		return handle_arch_prctl(arguments[0], arguments[1]);
	case SYS_set_tid_address:
		return process_self();
	/* in the box every program runs as the one user, number 0 */
	case SYS_getuid:
	case SYS_geteuid:
	case SYS_getgid:
	case SYS_getegid:
	case SYS_setuid:
	case SYS_setgid:
		return 0;
	case SYS_set_robust_list:
	case SYS_mprotect:
	case SYS_rt_sigaction:
	case SYS_rt_sigprocmask:
	case SYS_sigaltstack:
	case SYS_chown:
	case SYS_fchown:
	case SYS_utimensat:
	case SYS_fsync:
		return 0;	/* nothing to do, and that is fine */
	case SYS_umask:
		return 022;	/* the usual permissions setting */
	case SYS_socket:
		return -EAFNOSUPPORT;	/* the box has no network */
	case SYS_epoll_create1:
		return -ENOSYS;	/* programs then fall back to poll */
	case SYS_sendfile:
		return -EINVAL;	/* programs then copy with read and write */
	case SYS_symlink:
	case SYS_symlinkat:
	case SYS_link:
	case SYS_linkat:
		return -EPERM;	/* "not allowed": the box has no links */
	case SYS_readlink:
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
		process_exit(arguments[0]);
		thread_exit();
		return 0;
	default:
		fprintf(stderr, "box: system call %ld is not supported\n",
			number);
		return -ENOSYS;	/* "there is no such system call" */
	}
}
