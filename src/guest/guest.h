/*
 * guest.h - for programs that are built to run inside the box
 *
 * These programs are separate executable files. They do not use the C
 * library: all they can do is compute, and ask the operating system for
 * things with system calls. Inside the box those calls come to us.
 */

#pragma once

/* the numbers Linux gives to the system calls these programs use */
#define SYSTEM_CALL_WRITE	1
#define SYSTEM_CALL_YIELD	24
#define SYSTEM_CALL_EXIT	60

/*
 * Makes a system call: puts the number and the arguments in the registers
 * Linux expects, runs the "syscall" instruction, and returns the result.
 */
static inline long system_call(long number, long first, long second,
			       long third)
{
	long result;

	__asm__ volatile("syscall"
			 : "=a"(result)
			 : "a"(number), "D"(first), "S"(second), "d"(third)
			 : "rcx", "r11", "memory");
	return result;
}

/* writes @length bytes of @text to the terminal */
static inline void print(const char *text, long length)
{
	system_call(SYSTEM_CALL_WRITE, 1, (long)text, length);
}

/* ends the program */
static inline void finish(void)
{
	system_call(SYSTEM_CALL_EXIT, 0, 0, 0);
}
