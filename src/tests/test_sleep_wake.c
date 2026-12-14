/*
 * test_sleep_wake.c - a sleeping thread gets no turns until it is woken
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/thread.h>

/* what the two threads share; it lives in the box's data */
struct mailbox {
	int	waiter_id;	/* the thread that sleeps */
	int	letter_count;
};

/* sleeps until there is a letter, then reads it; three times */
static void waiter(void)
{
	struct mailbox *mailbox = box_mem();
	int taken;

	mailbox->waiter_id = thread_self();
	for (taken = 1; taken <= 3; taken++) {
		while (mailbox->letter_count == 0) {
			printf("  waiter: nothing there, going to sleep\n");
			thread_sleep();
		}
		mailbox->letter_count = mailbox->letter_count - 1;
		printf("  waiter: took letter %d\n", taken);
	}
}

/* posts a letter on every second turn, and wakes the waiter */
static void poster(void)
{
	struct mailbox *mailbox = box_mem();
	int turn;

	for (turn = 1; turn <= 6; turn++) {
		if (turn % 2 == 0) {
			printf("  poster: turn %d, posting a letter\n", turn);
			mailbox->letter_count = mailbox->letter_count + 1;
			thread_wake(mailbox->waiter_id);
		} else {
			printf("  poster: turn %d, nothing to post\n", turn);
		}
		thread_yield();
	}
}

int main(void)
{
	int round = 0;

	box_init();
	thread_spawn(waiter);
	thread_spawn(poster);
	while (box_run())
		round = round + 1;
	printf("both threads finished after %d rounds\n", round);
	return 0;
}
