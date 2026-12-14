/*
 * serve.c - the depot's side of an exchange
 *
 * Each piece of data is kept as a file in the depot's current directory,
 * called by its name.
 */

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <sands/depot.h>

#include "wire.h"

static char bytes[DEPOT_MOST_BYTES];

/* answers with a number, and then, if @size is not negative, the bytes */
static void answer(int connection, long size)
{
	wire_send(connection, &size, sizeof(size));
	if (size > 0)
		wire_send(connection, bytes, size);
}

/* depot_serve_one - carries out one request arriving on @connection */
bool depot_serve_one(int connection)
{
	struct wire_request request;
	char name[DEPOT_NAME_SIZE];
	struct stat description;
	int file;

	if (!wire_receive(connection, &request, sizeof(request)) ||
	    request.name_length >= DEPOT_NAME_SIZE ||
	    request.size > DEPOT_MOST_BYTES ||
	    !wire_receive(connection, name, request.name_length) ||
	    !wire_receive(connection, bytes, request.size))
		return false;
	name[request.name_length] = '\0';

	if (request.what == WIRE_HAS) {
		if (stat(name, &description) == 0)
			answer(connection, 0);
		else
			answer(connection, -1);
	} else if (request.what == WIRE_PUT) {
		file = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		wire_send(file, bytes, request.size);
		close(file);
		answer(connection, 0);
	} else {
		/* a missing file makes read() fail, which answers "no" */
		file = open(name, O_RDONLY);
		answer(connection, read(file, bytes, sizeof(bytes)));
		close(file);
	}
	return true;
}
