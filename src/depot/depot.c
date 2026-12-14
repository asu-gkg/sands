/*
 * depot.c - talking to a depot over the network
 *
 * Every exchange is one request and one answer. A request is a header (what
 * to do, how long the name is, how many bytes follow), then the name, then
 * the bytes. An answer is a number (the size of what follows, or -1 for
 * "no"), then that many bytes.
 */

#include <arpa/inet.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <sands/depot.h>

#include "wire.h"

int depot_connect(const char *address, int port)
{
	struct sockaddr_in where = { .sin_family = AF_INET };
	int connection = socket(AF_INET, SOCK_STREAM, 0);

	where.sin_port = htons(port);
	if (connection < 0 || inet_pton(AF_INET, address, &where.sin_addr) != 1)
		return -1;
	if (connect(connection, (struct sockaddr *)&where, sizeof(where)) != 0)
		return -1;
	wire_send_at_once(connection);
	return connection;
}

void depot_disconnect(int connection)
{
	close(connection);
}

/* sends one request and reads the number that begins the answer */
static long ask(int connection, char what, const char *name,
		const void *bytes, size_t size)
{
	struct wire_request request = { .what = what, .size = size };
	long answer;

	request.name_length = strlen(name);
	if (!wire_send(connection, &request, sizeof(request)) ||
	    !wire_send(connection, name, request.name_length) ||
	    !wire_send(connection, bytes, size) ||
	    !wire_receive(connection, &answer, sizeof(answer)))
		return -1;
	return answer;
}

bool depot_put(int connection, const char *name, const void *bytes,
	       size_t size)
{
	return ask(connection, WIRE_PUT, name, bytes, size) == 0;
}

bool depot_has(int connection, const char *name)
{
	return ask(connection, WIRE_HAS, name, NULL, 0) == 0;
}

long depot_get(int connection, const char *name, void *bytes, size_t room)
{
	long size = ask(connection, WIRE_GET, name, NULL, 0);

	if (size < 0 || (size_t)size > room)
		return -1;
	if (!wire_receive(connection, bytes, size))
		return -1;
	return size;
}
