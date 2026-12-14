/*
 * spin.c - a program for the box that does nothing but yield, forever
 *
 * The benchmark uses it to time one system call made from inside the box.
 */

#include "guest.h"

__attribute__((force_align_arg_pointer))
void _start(void)
{
	for (;;)
		system_call(SYSTEM_CALL_YIELD, 0, 0, 0);
}
