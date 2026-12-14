/*
 * test_fs_rollback.c - a file deleted inside the box comes back on checkout
 */

#include <stdio.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/thread.h>

/* the guest: writes a file, pauses, deletes the file, pauses */
static void guest_program(void)
{
	struct filesystem *fs = box_mem();

	fs_write(fs, "notes.txt", "hello");
	thread_yield();
	fs_remove(fs, "notes.txt");
	thread_yield();
}

/* prints what the host sees in the guest's file system */
static void show_notes(const char *when, struct filesystem *fs)
{
	const char *text = fs_read(fs, "notes.txt");

	if (text == NULL)
		printf("%-22s notes.txt does not exist\n", when);
	else
		printf("%-22s notes.txt contains \"%s\"\n", when, text);
}

int main(void)
{
	struct filesystem *fs;
	struct snap *snap_with_file;

	box_init();
	thread_spawn(guest_program);
	fs = box_mem();

	box_run();
	show_notes("after the guest wrote:", fs);
	snap_with_file = box_commit();

	box_run();
	show_notes("after the guest rm'd:", fs);

	box_checkout(snap_with_file);
	show_notes("after checkout:", fs);
	return 0;
}
