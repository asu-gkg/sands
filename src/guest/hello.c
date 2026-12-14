/*
 * hello.c - the simplest program for the box: print one line and exit
 */

#include "guest.h"

/* where the program starts; there is no C library to call main() for us */
__attribute__((force_align_arg_pointer))
void _start(void)
{
	static const char message[] = "hello from a real program in the box\n";

	print(message, sizeof(message) - 1);
	finish();
}
