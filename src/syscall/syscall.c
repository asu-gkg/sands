/*
 * syscall.c - what happens when a program in the box makes a system call
 *
 * Linux lets a process give it a small filter program that it runs before
 * every system call (the "seccomp" feature). Ours looks at the address of
 * the instruction making the call. If it is inside the box's region, Linux
 * does not perform the call and sends us the signal SIGSYS instead.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <sands/memory.h>
#include <sands/syscall.h>
#include <sands/thread.h>

/* write: the program prints @length bytes; only the terminal is supported */
static long handle_write(long file, const void *bytes, long length)
{
	if (file != STDOUT_FILENO && file != STDERR_FILENO)
		return -EBADF;	/* "that is not an open file" */

	/* first print what we ourselves still hold back, to keep the order */
	fflush(NULL);
	return write(file, bytes, length);
}

/* decides what system call @number does for the program, and its result */
static long handle_system_call(long number, long first, long second,
			       long third)
{
	switch (number) {
	case SYS_write:
		return handle_write(first, (const void *)second, third);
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

/* runs when Linux has stopped a system call made from inside the box */
static void on_trapped_call(int signal_number, siginfo_t *info, void *context)
{
	/* the program's registers as they were at its "syscall" instruction */
	ucontext_t *program = context;
	greg_t *registers = program->uc_mcontext.gregs;

	(void)signal_number;
	/* Linux passes a call's arguments in RDI, RSI and RDX, in that order */
	registers[REG_RAX] = handle_system_call(info->si_syscall,
						registers[REG_RDI],
						registers[REG_RSI],
						registers[REG_RDX]);
	/* the program finds the result in the RAX register when it resumes */
}

/* tells Linux to trap system calls whose instruction is in the box's region */
static void install_filter(void)
{
	/* the region is 4 GB, so the upper half of an address identifies it */
	unsigned int region_upper_half = MEMORY_ADDRESS >> 32;
	unsigned int address_upper_half_offset =
		offsetof(struct seccomp_data, instruction_pointer) + 4;
	struct sock_filter steps[] = {
		/* load the upper half of the calling instruction's address */
		BPF_STMT(BPF_LD | BPF_W | BPF_ABS, address_upper_half_offset),
		/* equal to the region's: go on; otherwise skip one step */
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, region_upper_half, 0, 1),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRAP),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
	};
	struct sock_fprog filter = { .len = 4, .filter = steps };

	/* Linux only accepts a filter from a process that gave this promise */
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0)
		abort();
	if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &filter) != 0)
		abort();
}

/* syscall_init - from now on, system calls from inside the box come to us */
void syscall_init(void)
{
	struct sigaction action = {
		.sa_sigaction = on_trapped_call,
		.sa_flags = SA_SIGINFO | SA_NODEFER,
	};

	if (sigaction(SIGSYS, &action, NULL) != 0)
		abort();
	install_filter();
}
