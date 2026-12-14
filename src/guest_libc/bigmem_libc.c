/*
 * bigmem_libc.c - an ordinary C program that uses a lot of memory
 *
 * malloc() gets small pieces from the heap and large ones as mapped memory,
 * so this exercises both.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LARGE_SIZE	(2 * 1024 * 1024)

int main(void)
{
	char *large, *small;
	int round;

	for (round = 1; round <= 3; round++) {
		large = malloc(LARGE_SIZE);
		small = malloc(100);
		if (large == NULL || small == NULL) {
			printf("  program: round %d: out of memory\n", round);
			return 1;
		}
		memset(large, round, LARGE_SIZE);
		snprintf(small, 100, "round %d", round);
		printf("  program: %s, 2 MB filled, last byte is %d\n", small,
		       large[LARGE_SIZE - 1]);
		free(large);
		free(small);
	}
	return 0;
}
