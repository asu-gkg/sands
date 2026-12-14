/*
 * echo_libc.c - prints its arguments and ends with how many there were
 *
 * Other programs start this one to check that they can start programs.
 */

#include <stdio.h>

int main(int argument_count, char **arguments)
{
	int i;

	printf("    echo:");
	for (i = 1; i < argument_count; i++)
		printf(" %s", arguments[i]);
	printf("\n");
	return argument_count - 1;
}
