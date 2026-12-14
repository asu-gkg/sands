/*
 * wire.h - what a box and a depot send each other; for those two only
 */

#pragma once

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/socket.h>
#include <unistd.h>

#define WIRE_PUT	'P'	/* store the bytes under the name */
#define WIRE_GET	'G'	/* send back what is stored under the name */
#define WIRE_HAS	'H'	/* is anything stored under the name? */

struct wire_request {
	char	what;		/* one of the three above */
	size_t	name_length;
	size_t	size;		/* of the bytes that follow the name */
};

/*
 * By default a connection holds small pieces back for a while, hoping to
 * send them together with later ones. Our exchanges are many small pieces
 * that each wait for an answer, so that would cost 40 ms every time.
 */
static inline void wire_send_at_once(int connection)
{
	int yes = 1;

	setsockopt(connection, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
}

/* a connection may deliver less than asked for; these two keep at it */
static inline bool wire_send(int connection, const void *bytes, size_t size)
{
	const char *next = bytes;
	long done;

	while (size > 0) {
		done = write(connection, next, size);
		if (done <= 0)
			return false;
		next = next + done;
		size = size - done;
	}
	return true;
}

static inline bool wire_receive(int connection, void *bytes, size_t size)
{
	char *next = bytes;
	long done;

	while (size > 0) {
		done = read(connection, next, size);
		if (done <= 0)
			return false;
		next = next + done;
		size = size - done;
	}
	return true;
}
