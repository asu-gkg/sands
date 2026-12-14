/*
 * syscall.h - what happens when a program in the box makes a system call
 *
 * A program asks the operating system for things (print this, exit, ...)
 * with system calls. For code inside the box those calls do not reach
 * Linux: they are handed to us, and we decide what each one does. That is
 * how the box plays the part of the operating system for its programs.
 */

#pragma once

/*
 * From now on, system calls made by code inside the box come to us. Our own
 * code, outside the box, keeps calling Linux as before. Call this once,
 * after memory_create(); it cannot be undone and copies of the box keep it.
 */
void syscall_init(void);
