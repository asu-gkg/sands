/*
 * select_calls.c - "select": an older way to ask what "poll" asks
 *
 * The program hands in up to three sets of descriptors: those it wants to
 * read, those it wants to write, and those to watch for trouble. The call
 * waits until some can be read or written, then leaves in each set only
 * the descriptors that are ready.
 */

#include <poll.h>
#include <sys/select.h>

#include <sands/process.h>

#include "calls.h"

static bool is_in(const fd_set *set, int descriptor)
{
	return set != NULL && FD_ISSET(descriptor, set);
}

/* empties @set, then puts back each asked descriptor that got @event */
static long keep_ready(fd_set *set, const struct pollfd *asked, int count,
		       short event)
{
	long ready = 0;
	int index;

	if (set == NULL)
		return 0;
	FD_ZERO(set);
	for (index = 0; index < count; index++) {
		if ((asked[index].events & asked[index].revents & event) == 0)
			continue;
		FD_SET(asked[index].fd, set);
		ready = ready + 1;
	}
	return ready;
}

long call_select(int descriptor_limit, fd_set *readable, fd_set *writable,
		 fd_set *in_trouble, int timeout)
{
	struct pollfd asked[PROCESS_MOST_OPEN_FILES];
	int count = 0;
	int descriptor;

	if (descriptor_limit > PROCESS_MOST_OPEN_FILES)
		descriptor_limit = PROCESS_MOST_OPEN_FILES;
	for (descriptor = 0; descriptor < descriptor_limit; descriptor++) {
		asked[count].fd = descriptor;
		asked[count].events = 0;
		if (is_in(readable, descriptor))
			asked[count].events |= POLLIN;
		if (is_in(writable, descriptor))
			asked[count].events |= POLLOUT;
		if (asked[count].events != 0)
			count = count + 1;
	}
	call_poll(asked, count, timeout);

	/* nothing in the box gets into the kind of trouble meant here */
	if (in_trouble != NULL)
		FD_ZERO(in_trouble);
	return keep_ready(readable, asked, count, POLLIN) +
	       keep_ready(writable, asked, count, POLLOUT);
}
