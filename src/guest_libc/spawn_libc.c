/*
 * spawn_libc.c - an ordinary C program that starts other programs
 *
 * First it starts one and waits for it. Then it starts another with its
 * output going into a pipe, and reads what it said from the pipe.
 */

#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

int main(void)
{
	char *first[] = { "echo", "one", "two", NULL };
	char *second[] = { "echo", "into", "the", "pipe", NULL };
	posix_spawn_file_actions_t actions;
	char said[100];
	int ends[2], status;
	pid_t child;
	long length;

	posix_spawn(&child, "/bin/echo_libc", NULL, NULL, first, environ);
	waitpid(child, &status, 0);
	printf("  parent: child %d ended with status %d\n", (int)child,
	       WEXITSTATUS(status));

	/* the second child's standard output is the writing end of a pipe */
	pipe(ends);
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, ends[1], 1);
	posix_spawn_file_actions_addclose(&actions, ends[0]);
	posix_spawn(&child, "/bin/echo_libc", &actions, NULL, second, environ);
	close(ends[1]);

	length = read(ends[0], said, sizeof(said) - 1);
	said[length - 1] = '\0';	/* drop the line end */
	waitpid(child, &status, 0);
	printf("  parent: child %d said \"%s\" and ended with status %d\n",
	       (int)child, said, WEXITSTATUS(status));
	return 0;
}
