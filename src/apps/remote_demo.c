/*
 * remote_demo.c - a program is started on one "machine", and continues on
 * another that never loaded it
 *
 * Usage, with a depot running on PORT (see build/depot):
 *	build/remote_demo start PORT	runs the counter, uploads a snapshot
 *	build/remote_demo continue PORT	downloads it and runs on from there
 *
 * The two are separate processes that share nothing but the depot, which is
 * exactly the situation of two machines.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sands/box.h>
#include <sands/depot.h>

/* starts the counter program, lets it count to 3, and uploads the box */
static int start(int depot)
{
	struct snap *snap;
	long sent;

	if (box_load("build/guest/counter_libc") < 0)
		return 1;
	box_run();
	box_run();
	box_run();
	snap = box_commit();
	sent = box_push(depot, "counted-to-3", snap);
	printf("start: uploaded the snapshot, %ld pages were new to the depot\n",
	       sent);
	return 0;
}

/* downloads the box and gives the program in it two more turns */
static int go_on(int depot)
{
	struct snap *snap = box_pull(depot, "counted-to-3");

	if (snap == NULL) {
		puts("continue: there is no such snapshot in the depot");
		return 1;
	}
	box_checkout(snap);
	puts("continue: downloaded the snapshot; the program runs on:");
	box_run();
	box_run();
	return 0;
}

int main(int argument_count, char **arguments)
{
	int depot;

	if (argument_count != 3) {
		puts("usage: remote_demo start|continue PORT");
		return 1;
	}
	box_init();
	depot = depot_connect("127.0.0.1", atoi(arguments[2]));
	if (depot < 0) {
		puts("cannot reach the depot");
		return 1;
	}
	if (strcmp(arguments[1], "start") == 0)
		return start(depot);
	return go_on(depot);
}
