/*
 * fork_libc.c - an ordinary C program that uses fork()
 *
 * The child changes variables in every kind of memory before it starts
 * another program. The parent must not see any of those changes.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int in_data = 1;

int main(void)
{
	char *arguments[] = { "echo", "started", "after", "fork", NULL };
	char *on_heap = malloc(32);
	int on_stack = 1;
	int status;
	pid_t child;

	strcpy(on_heap, "the parent's");
	fflush(stdout);
	child = fork();
	if (child == 0) {
		in_data = 99;
		on_stack = 99;
		strcpy(on_heap, "the child's");
		printf("  child:  my values are %d, %d, \"%s\"\n", in_data,
		       on_stack, on_heap);
		fflush(stdout);
		execv("/bin/echo_libc", arguments);
		_exit(100);
	}
	waitpid(child, &status, 0);
	printf("  parent: the child ended with status %d\n",
	       WEXITSTATUS(status));
	printf("  parent: my values are %d, %d, \"%s\"\n", in_data, on_stack,
	       on_heap);
	fflush(stdout);

	/* a child that changes things and ends without starting a program */
	child = fork();
	if (child == 0) {
		in_data = 7;
		_exit(42);
	}
	waitpid(child, &status, 0);
	printf("  parent: a second child ended with status %d;"
	       " in_data is still %d\n", WEXITSTATUS(status), in_data);
	return 0;
}
