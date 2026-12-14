/*
 * depot.h - a place on the network that keeps named pieces of data
 *
 * A depot is a separate program, started with "build/depot". Boxes on any
 * machine connect to it to leave data under a name and to fetch it back.
 * It is how pages and snapshots get from one machine to another.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* the longest name, and the most bytes one piece of data may have */
#define DEPOT_NAME_SIZE		128
#define DEPOT_MOST_BYTES	(1024 * 1024)

/*
 * Connects to the depot at @address (numbers and dots, such as
 * "127.0.0.1") and @port. Returns a connection, or -1 if that failed.
 */
int depot_connect(const char *address, int port);
void depot_disconnect(int connection);

/* stores @size bytes under @name, replacing what was there */
bool depot_put(int connection, const char *name, const void *bytes,
	       size_t size);
/* copies what is stored under @name to @bytes; returns its size, or -1 */
long depot_get(int connection, const char *name, void *bytes, size_t room);
/* tells whether anything is stored under @name */
bool depot_has(int connection, const char *name);

/*
 * For the depot program itself: carries out one request that arrives on
 * @connection. Returns false when the other side has hung up.
 */
bool depot_serve_one(int connection);
