/*
 * syscall.c - what happens when a program in the box makes a system call
 *
 * Linux lets a process give it a small filter program that it runs before
 * every system call (the "seccomp" feature). Ours looks at the address of
 * the instruction making the call. If it is inside the box's region, Linux
 * does not perform the call and sends us the signal SIGSYS instead.
 */

#define _GNU_SOURCE
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <ucontext.h>

#include <sands/memory.h>
#include <sands/syscall.h>
#include <sands/thread.h>

#include "calls.h"
#include "fs_register.h"

/* the registers of the program at the call being handled just now */
static greg_t *trapped_registers;

/* calls_trapped_registers - copies those registers out for calls.c */
void calls_trapped_registers(struct thread_registers *registers)
{
	greg_t *from = trapped_registers;

	registers->rax = from[REG_RAX];
	registers->rbx = from[REG_RBX];
	registers->rcx = from[REG_RCX];
	registers->rdx = from[REG_RDX];
	registers->rsi = from[REG_RSI];
	registers->rdi = from[REG_RDI];
	registers->rbp = from[REG_RBP];
	registers->rsp = from[REG_RSP];
	registers->r8 = from[REG_R8];
	registers->r9 = from[REG_R9];
	registers->r10 = from[REG_R10];
	registers->r11 = from[REG_R11];
	registers->r12 = from[REG_R12];
	registers->r13 = from[REG_R13];
	registers->r14 = from[REG_R14];
	registers->r15 = from[REG_R15];
	registers->rip = from[REG_RIP];
}

/* whether to print every system call a program makes, and its result */
static bool tracing;

/* the FS register value our own code needs; read once, at the start */
static unsigned long host_fs_base;

/*
 * Runs when Linux has stopped a system call made from inside the box.
 *
 * It starts with the program's FS value still in place, so it must not use
 * anything of the C library until it has put our own value back.
 */
__attribute__((no_stack_protector))
static void on_trapped_call(int signal_number, siginfo_t *info, void *context)
{
	/* the program's registers as they were at its "syscall" instruction */
	ucontext_t *program = context;
	greg_t *registers = program->uc_mcontext.gregs;
	/* Linux passes a call's six arguments in these registers, in order */
	long arguments[6] = {
		registers[REG_RDI], registers[REG_RSI], registers[REG_RDX],
		registers[REG_R10], registers[REG_R8], registers[REG_R9],
	};
	unsigned long program_fs_base;

	(void)signal_number;
	write_fs_register(host_fs_base);
	trapped_registers = registers;

	/* the program finds the result in the RAX register when it resumes */
	registers[REG_RAX] = calls_handle(info->si_syscall, arguments);
	if (tracing)
		fprintf(stderr, "box: call %d(%#lx, %#lx, %#lx) = %lld\n",
			info->si_syscall, arguments[0], arguments[1],
			arguments[2], (long long)registers[REG_RAX]);

	program_fs_base = thread_fs_base();
	if (program_fs_base != 0)
		write_fs_register(program_fs_base);
}

/* tells Linux to trap system calls whose instruction is in the box's region */
static void install_filter(void)
{
	/*
	 * The region is a few times 4 GB, a power of two. So all addresses
	 * in it, and no others, have the same upper half once the bits
	 * that count those 4 GB pieces are cleared.
	 */
	unsigned int region_upper_half = MEMORY_ADDRESS >> 32;
	unsigned int piece_count = MEMORY_REGION_SIZE >> 32;
	unsigned int without_piece_bits = ~(piece_count - 1);
	unsigned int address_upper_half_offset =
		offsetof(struct seccomp_data, instruction_pointer) + 4;
	struct sock_filter steps[] = {
		/* load the upper half of the calling instruction's address */
		BPF_STMT(BPF_LD | BPF_W | BPF_ABS, address_upper_half_offset),
		BPF_STMT(BPF_ALU | BPF_AND | BPF_K, without_piece_bits),
		/* equal to the region's: go on; otherwise skip one step */
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, region_upper_half, 0, 1),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRAP),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
	};
	struct sock_fprog filter = { .len = 5, .filter = steps };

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

	/* set SANDS_TRACE in the environment to see every call made */
	tracing = getenv("SANDS_TRACE") != NULL;
	host_fs_base = read_fs_register();
	if (sigaction(SIGSYS, &action, NULL) != 0)
		abort();
	install_filter();
}
