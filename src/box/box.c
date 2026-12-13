/*
 * box.c - the smallest sandbox: one set of registers plus one block of memory
 *
 * The guest's data and stack both live inside the block, so copying the
 * registers and the block captures everything the guest is.
 */

#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <sys/mman.h>

#include <sands/box.h>

#define MEM_SIZE	(256 * 1024)
#define STACK_SIZE	(MEM_SIZE / 2)	/* the upper half of the block */

struct snap {
	ucontext_t	guest_regs;
	char		guest_mem[MEM_SIZE];
};

/* the guest's memory: its data in the lower half, its stack in the upper */
static char *guest_mem;
/* the guest's registers while it is paused */
static ucontext_t guest_regs;
/* the host's registers while the guest runs; box_yield() returns to them */
static ucontext_t host_regs;

/* box_init - creates the box; @guest starts on the first box_run() */
void box_init(void (*guest)(void))
{
	guest_mem = mmap(NULL, MEM_SIZE, PROT_READ | PROT_WRITE,
			 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (guest_mem == MAP_FAILED)
		abort();

	getcontext(&guest_regs);
	guest_regs.uc_stack.ss_sp = guest_mem + MEM_SIZE - STACK_SIZE;
	guest_regs.uc_stack.ss_size = STACK_SIZE;
	makecontext(&guest_regs, guest, 0);
}

/* box_mem - returns the start of the guest's memory */
void *box_mem(void)
{
	return guest_mem;
}

/* box_run - runs the guest until it yields */
void box_run(void)
{
	swapcontext(&host_regs, &guest_regs);
}

/* box_yield - called by the guest to pause itself */
void box_yield(void)
{
	swapcontext(&guest_regs, &host_regs);
}

/* box_commit - saves the paused guest's registers and memory */
struct snap *box_commit(void)
{
	struct snap *snap = malloc(sizeof(*snap));

	snap->guest_regs = guest_regs;
	memcpy(snap->guest_mem, guest_mem, MEM_SIZE);
	return snap;
}

/* box_checkout - puts the guest back to where it was at @snap */
void box_checkout(const struct snap *snap)
{
	guest_regs = snap->guest_regs;
	memcpy(guest_mem, snap->guest_mem, MEM_SIZE);
}
