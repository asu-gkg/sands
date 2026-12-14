/*
 * test_remote.c - one box is started, uploaded to a depot, and then
 * continued by three separate processes at the same time
 *
 * Each process is started fresh from its program file, so they share
 * nothing but the depot: the situation of four machines.
 *
 * Run it from the top directory of the project, after "make".
 */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define PORT	"47640"

/* starts @program as a new process and returns its id */
static int launch(const char *program, const char *first, const char *second)
{
	int id = fork();

	if (id == 0) {
		execl(program, program, first, second, NULL);
		perror(program);
		exit(1);
	}
	return id;
}

int main(void)
{
	char directory[] = "/tmp/sands-depot-XXXXXX";
	int depot, machines[3];
	int i;

	if (mkdtemp(directory) == NULL)
		return 1;
	depot = launch("build/depot", directory, PORT);
	sleep(1);	/* give the depot time to start listening */

	puts("--- machine A: start the program and upload the box");
	fflush(stdout);
	waitpid(launch("build/remote_demo", "start", PORT), NULL, 0);

	puts("--- machines B, C and D: each downloads the box and goes on");
	fflush(stdout);
	for (i = 0; i < 3; i++)
		machines[i] = launch("build/remote_demo", "continue", PORT);
	for (i = 0; i < 3; i++)
		waitpid(machines[i], NULL, 0);

	kill(depot, SIGTERM);
	return 0;
}
