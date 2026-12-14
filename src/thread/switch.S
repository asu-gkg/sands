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
 * void jump_to_program(void *entry, void *stack_pointer);
 *
 * Starts a loaded program: moves to its stack and jumps to its first
 * instruction. Does not return.
 */
	.globl	jump_to_program
	.type	jump_to_program, @function
jump_to_program:
	movq	%rsi, %rsp
	xorl	%edx, %edx	/* a starting program expects zero in RDX */
	jmp	*%rdi

/* tells the linker that this file does not need an executable stack */
	.section .note.GNU-stack, "", @progbits
