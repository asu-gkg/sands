/*
 * process_calls.c - the system calls that start, replace and collect
 * programs
 *
 * A process cannot be duplicated: there is one memory. What works is to
 * make a child that borrows the parent's memory for a moment and then
 * replaces itself with a new program; the parent waits until it has. For
 * "fork", which promises the parent an untouched memory, the parent's
 * memory is saved before the child runs and put back afterwards.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <string.h>
#include <sys/wait.h>

#include <sands/fs.h>
#include <sands/process.h>
#include <sands/program.h>

#include "calls.h"

/*
 * vfork, and clone asked to act like it: a child on the caller's memory.
 * With @keeps_parent_memory, as for fork, the caller's memory is saved
 * first and put back when the child stops using it.
 */
long call_spawn_child(unsigned long child_stack, bool keeps_parent_memory)
{
	struct thread_registers registers;
	int child = process_create(process_self());
	int thread;

	if (child < 0)
		return child;
	calls_trapped_registers(&registers);
	if (keeps_parent_memory &&
	    process_save_for(child, registers.rsp) < 0) {
		process_discard(child);
		return -ENOMEM;
	}

	/* the child goes on from this very call, and is told "0" */
	calls_trapped_registers(&registers);
	registers.rax = 0;
	if (child_stack != 0)
		registers.rsp = child_stack;
	thread = thread_spawn_with(&registers);
	if (thread < 0) {
		process_discard(child);
		return -EAGAIN;
	}
	thread_set_fs_base_of(thread, thread_fs_base());
	process_set_thread(child, thread);
	process_lend_to(child);

	/*
	 * The parent goes on from the same call too, told the child's
	 * number, but only once the child has stopped borrowing its memory.
	 */
	calls_trapped_registers(&registers);
	registers.rax = child;
	thread_park_with(&registers);
	return 0;	/* not reached */
}

/* the strings of the program being started, kept safe while it is loaded */
static char pool[256 * 1024];

/* copies the list of strings at @list, which ends with NULL, into the pool */
static int gather(const char *const *list, const char **gathered,
		  size_t *used)
{
	size_t length;
	int count = 0;

	while (list != NULL && list[count] != NULL &&
	       count < STARTUP_MOST_STRINGS) {
		length = strlen(list[count]) + 1;
		if (*used + length > sizeof(pool))
			break;
		memcpy(pool + *used, list[count], length);
		gathered[count] = pool + *used;
		*used = *used + length;
		count = count + 1;
	}
	return count;
}

/* execve: the calling process replaces its program with the one at @path */
long call_execute(const char *path, const char *const *arguments,
		  const char *const *variables)
{
	static struct program_strings strings;
	static struct program_start start;
	static char path_copy[1024];
	size_t used = 0;

	/* the old program's memory may be wiped, so copy what we need of it */
	strncpy(path_copy, path, sizeof(path_copy) - 1);
	strings.argument_count = gather(arguments, strings.arguments, &used);
	strings.variable_count = gather(variables, strings.variables, &used);
	if (fs_lookup(process_current_directory(), path_copy) < 0)
		return -ENOENT;

	/*
	 * A waiting parent may go on now. This comes before loading,
	 * because a forked child keeps its parent's saved memory in the
	 * very space that its new program is loaded into.
	 */
	process_return_loan();
	if (!program_load(process_self(), process_current_directory(),
			  path_copy, &strings, &start)) {
		/* too late to report: the old program is no longer ours */
		process_exit(127);
		thread_exit();
	}
	process_close_marked();
	thread_set_fs_base(0);
	thread_restart_at(start.entry, start.startup_words, start.word_count);
	return 0;	/* not reached */
}

/* wait4: collects a child that has ended, and reports how it ended */
/* how Linux packs "exited with this status" or "killed by this signal" */
static int packed_status(int status)
{
	if (status < 0)
		return -status;		/* the signal's number, as it is */
	return (status & 0xff) << 8;
}

long call_wait(int *status_out, int options)
{
	int status = 0;
	int child = process_wait(&status, (options & WNOHANG) == 0);

	if (child > 0 && status_out != NULL)
		*status_out = packed_status(status);
	return child;
}

/* signals that do nothing to a program which has not asked for them */
static bool is_ignored_signal(int signal)
{
	return signal == SIGCHLD || signal == SIGURG ||
	       signal == SIGWINCH || signal == SIGCONT;
}

/*
 * kill: sends a signal to a process. Programs in the box cannot handle
 * signals yet, so every signal does what it does to a program that has
 * not asked for it: most of them end the process.
 */
long call_kill(int process, int signal)
{
	int result;

	if (signal == 0 || is_ignored_signal(signal))
		return 0;
	if (process <= 0)
		return -ENOSYS;		/* groups of processes: not yet */
	result = process_kill(process, signal);
	if (result == 0 && process == process_self())
		thread_exit();
	return result;
}
