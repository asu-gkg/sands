/*
 * depot.c - the depot: keeps named pieces of data for boxes on any machine
 *
 * Usage:	build/depot DIRECTORY PORT
 *
 * The data is kept as files in DIRECTORY. Each connection is served by a
 * process of its own.
 */

#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include <sands/depot.h>

#include "../depot/wire.h"

int main(int argument_count, char **arguments)
{
	struct sockaddr_in where = { .sin_family = AF_INET };
	int listener = socket(AF_INET, SOCK_STREAM, 0);
	int connection, yes = 1;

	if (argument_count != 3 || chdir(arguments[1]) != 0) {
		puts("usage: depot DIRECTORY PORT");
		return 1;
	}
	where.sin_port = htons(atoi(arguments[2]));
	setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
	if (bind(listener, (struct sockaddr *)&where, sizeof(where)) != 0 ||
	    listen(listener, 64) != 0) {
		perror("depot");
		return 1;
	}
	signal(SIGCHLD, SIG_IGN);	/* finished helpers need no farewell */

	for (;;) {
		connection = accept(listener, NULL, NULL);
		if (connection < 0)
			continue;
		if (fork() == 0) {
			wire_send_at_once(connection);
			while (depot_serve_one(connection))
				;
			return 0;
		}
		close(connection);
	}
}
