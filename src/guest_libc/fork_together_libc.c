/*
 * fork_together_libc.c - a use of fork() that sands does not support
 *
 * The child does not start a program; it waits for a message from its
 * parent. The two would have to run at the same time.
 */

#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
	int pipe_ends[2];
	char message[8];
	pid_t child;

	pipe(pipe_ends);
	child = fork();
	if (child == 0) {
		read(pipe_ends[0], message, sizeof(message));
		printf("  child:  got \"%s\"\n", message);
		fflush(stdout);
		_exit(0);
	}
	write(pipe_ends[1], "hello", 6);
	waitpid(child, NULL, 0);
	puts("  parent: the child ended");
	fflush(stdout);
	return 0;
}
