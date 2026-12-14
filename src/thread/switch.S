/*
 * switch.S - moving the processor from one stack to another
 *
 * Written after Caladan's runtime/switch.S (Apache License 2.0).
 *
 * A thread that is paused has everything it needs on its own stack. So
 * switching threads comes down to switching stacks: save a few registers on
 * the stack we leave, remember where that stack now ends, go to the other
 * stack, and take back the registers saved there earlier.
 */

	.text

/*
 * void switch_stacks(void **save_stack_pointer, void *load_stack_pointer);
 *
 * Pauses the caller and resumes whatever was paused on the other stack.
 * Returns when someone switches back to the stack we left.
 */
	.globl	switch_stacks
	.type	switch_stacks, @function
switch_stacks:
	/* the six registers a function must hand back unchanged */
	pushq	%rbp
	pushq	%rbx
	pushq	%r12
	pushq	%r13
	pushq	%r14
	pushq	%r15

	movq	%rsp, (%rdi)	/* remember where the stack we leave ends */
	movq	%rsi, %rsp	/* from here on we are on the other stack */

	popq	%r15
	popq	%r14
	popq	%r13
	popq	%r12
	popq	%rbx
	popq	%rbp
	ret			/* return to where that stack was paused */

/*
 * void switch_to_registers(void **save_stack_pointer,
 *			    const struct thread_registers *registers,
 *			    unsigned long fs_base);
 *
 * Pauses the caller like switch_stacks(), then makes the processor go on
 * with exactly the given registers: that is how a program starts, and how
 * it goes on after a system call that we did not return from in the usual
 * way. If @fs_base is not zero it is put in the FS register first.
 *
 * The fields of struct thread_registers are 8 bytes each, in this order:
 * rax rbx rcx rdx rsi rdi rbp rsp r8 r9 r10 r11 r12 r13 r14 r15 rip.
 */
	.globl	switch_to_registers
	.type	switch_to_registers, @function
switch_to_registers:
	pushq	%rbp
	pushq	%rbx
	pushq	%r12
	pushq	%r13
	pushq	%r14
	pushq	%r15
	movq	%rsp, (%rdi)

	testq	%rdx, %rdx
	jz	1f
	wrfsbase %rdx
1:
	/* the jump at the end must not need a register: keep its target here */
	movq	128(%rsi), %rax
	movq	%rax, resume_target(%rip)

	movq	%rsi, %r11		/* r11 points at the registers */
	movq	0(%r11), %rax
	movq	8(%r11), %rbx
	movq	16(%r11), %rcx
	movq	24(%r11), %rdx
	movq	32(%r11), %rsi
	movq	40(%r11), %rdi
	movq	48(%r11), %rbp
	movq	56(%r11), %rsp
	movq	64(%r11), %r8
	movq	72(%r11), %r9
	movq	80(%r11), %r10
	movq	96(%r11), %r12
	movq	104(%r11), %r13
	movq	112(%r11), %r14
	movq	120(%r11), %r15
	movq	88(%r11), %r11		/* last: this overwrites our pointer */
	jmp	*resume_target(%rip)

	.local	resume_target
	.comm	resume_target, 8, 8

/* tells the linker that this file does not need an executable stack */
	.section .note.GNU-stack, "", @progbits
