/*
 * kill_libc.c - an ordinary C program that stops a child that takes too
 * long, as a program does when a command runs past its time limit
 */

#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

int main(void)
{
	char *never_ends[] = { "spin", NULL };
	int status;
	pid_t child;

	posix_spawn(&child, "/bin/spin", NULL, NULL, never_ends, environ);
	usleep(20 * 1000);		/* the child runs meanwhile */
	kill(child, SIGKILL);
	waitpid(child, &status, 0);

	if (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL)
		puts("  parent: the child was killed, as asked");
	else
		puts("  parent: WRONG: the child was not killed");
	fflush(stdout);
	return 0;
}
