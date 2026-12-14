/*
 * fs_register.h - reading and setting the processor's FS register
 *
 * Code built with the C library finds its private per-thread data through
 * this register. The program in the box and our own code each have their
 * own such data, so the register must be switched whenever control passes
 * from one to the other.
 */

#pragma once

static inline unsigned long read_fs_register(void)
{
	unsigned long value;

	__asm__ volatile("rdfsbase %0" : "=r"(value));
	return value;
}

static inline void write_fs_register(unsigned long value)
{
	__asm__ volatile("wrfsbase %0" : : "r"(value));
}
