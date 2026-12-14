/*
 * counter.c - a program for the box that counts, pausing after each number
 *
 * It keeps its count in two places: a variable on its stack and a variable
 * in its data. Both must come back when the box is checked out.
 */

#include "guest.h"

static int count_in_data;

/* prints "count: " followed by a one-digit number */
static void print_count(const char *where, long where_length, int count)
{
	char digit = '0' + count % 10;

	print(where, where_length);
	print(&digit, 1);
	print("\n", 1);
}

__attribute__((force_align_arg_pointer))
void _start(void)
{
	static const char on_stack[] = "  program: count on its stack is ";
	static const char in_data[] = "  program: count in its data is  ";
	int count_on_stack = 0;

	for (;;) {
		count_on_stack = count_on_stack + 1;
		count_in_data = count_in_data + 1;
		print_count(on_stack, sizeof(on_stack) - 1, count_on_stack);
		print_count(in_data, sizeof(in_data) - 1, count_in_data);
		system_call(SYSTEM_CALL_YIELD, 0, 0, 0);
	}
}
