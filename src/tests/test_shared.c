/*
 * test_shared.c - what a copy writes into shared memory, the original sees;
 * what it writes into ordinary memory, the original does not
 */

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include <sands/shared.h>

int main(void)
{
	int *shared_number;
	int *private_number = malloc(sizeof(int));
	void *first_block, *second_block;

	shared_init();
	shared_number = shared_alloc(sizeof(int));
	*shared_number = 1;
	*private_number = 1;

	if (fork() == 0) {
		/* this is the copy */
		shared_lock();
		*shared_number = 2;
		shared_unlock();
		*private_number = 2;
		return 0;
	}
	wait(NULL);
	printf("shared number:  %d (expected 2)\n", *shared_number);
	printf("private number: %d (expected 1)\n", *private_number);

	/* memory that is given back is handed out again */
	first_block = shared_alloc(1000);
	shared_free(first_block);
	second_block = shared_alloc(1000);
	if (first_block == second_block)
		puts("a freed block was reused");
	else
		puts("a freed block was NOT reused");
	return 0;
}
