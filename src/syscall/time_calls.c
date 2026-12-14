/*
 * time_calls.c - the system calls with which a program waits for a time
 *
 * A sleeping program must not stop the whole box: the other threads go on
 * having their turns until the time has come.
 */

#include <stdbool.h>
#include <time.h>

#include <sands/thread.h>

#include "calls.h"

/* whether the time @first comes before the time @second */
static bool comes_before(const struct timespec *first,
			 const struct timespec *second)
{
	if (first->tv_sec != second->tv_sec)
		return first->tv_sec < second->tv_sec;
	return first->tv_nsec < second->tv_nsec;
}

/* sleeps until the clock @clock shows @wake_time */
long call_sleep_until(int clock, const struct timespec *wake_time)
{
	struct timespec now;

	clock_gettime(clock, &now);
	while (comes_before(&now, wake_time)) {
		thread_yield();
		clock_gettime(clock, &now);
	}
	return 0;
}

/* nanosleep: sleeps for @duration */
long call_sleep_for(int clock, const struct timespec *duration)
{
	struct timespec wake_time;

	clock_gettime(clock, &wake_time);
	wake_time.tv_sec = wake_time.tv_sec + duration->tv_sec;
	wake_time.tv_nsec = wake_time.tv_nsec + duration->tv_nsec;
	if (wake_time.tv_nsec >= 1000000000L) {
		wake_time.tv_sec = wake_time.tv_sec + 1;
		wake_time.tv_nsec = wake_time.tv_nsec - 1000000000L;
	}
	return call_sleep_until(clock, &wake_time);
}
