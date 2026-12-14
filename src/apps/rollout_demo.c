/*
 * rollout_demo.c - three copies of one box try three different fixes at the
 * same time; the original then looks at each result and adopts one of them
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/shell.h>
#include <sands/thread.h>

#define COPY_COUNT	3

/* everything inside the box: its files, and a terminal to talk through */
struct machine {
	struct filesystem	fs;
	char			command[128];
	char			output[SHELL_OUTPUT_SIZE];
};

static const char *fixes[COPY_COUNT] = {
	"echo return a + b; > code.c",
	"echo return a - b; > code.c",
	"rm code.c",
};

/* the guest: a shell that runs one command each time the box is run */
static void shell_program(void)
{
	struct machine *machine = box_mem();

	for (;;) {
		thread_yield();
		shell_run_command(&machine->fs, machine->command,
				  machine->output);
	}
}

/* types @command into the box and returns what the shell printed */
static const char *type_command(struct machine *machine, const char *command)
{
	strcpy(machine->command, command);
	box_run();
	return machine->output;
}

/* the name under which copy @copy_number leaves its result */
static const char *tag_of(int copy_number)
{
	static const char *names[COPY_COUNT] = { "fix 0", "fix 1", "fix 2" };

	return names[copy_number];
}

/* what one copy does: apply its own fix, commit, and tag the snapshot */
static void try_fix(struct machine *machine, int copy_number)
{
	struct snap *snap;

	type_command(machine, fixes[copy_number]);
	snap = box_commit();
	box_tag(tag_of(copy_number), snap);
	box_release(snap);
	printf("copy %d:   $ %s\n", copy_number, fixes[copy_number]);
}

/* the original: puts its own box into the state copy @copy_number left */
static void look_at_result(struct machine *machine, int copy_number)
{
	struct snap *snap = box_find_tag(tag_of(copy_number));

	box_checkout(snap);
	box_release(snap);
	printf("original: at \"%s\", code.c: %s", tag_of(copy_number),
	       type_command(machine, "cat code.c"));
}

int main(void)
{
	struct machine *machine;
	int copy_ids[COPY_COUNT];
	int copy_number;

	box_init();
	thread_spawn(shell_program);
	machine = box_mem();
	box_run();

	type_command(machine, "echo return 0; > code.c");
	printf("original: code.c: %s", type_command(machine, "cat code.c"));

	for (copy_number = 0; copy_number < COPY_COUNT; copy_number++) {
		copy_ids[copy_number] = box_fork();
		if (copy_ids[copy_number] == 0) {
			try_fix(machine, copy_number);
			return 0;
		}
	}
	for (copy_number = 0; copy_number < COPY_COUNT; copy_number++)
		box_wait(copy_ids[copy_number]);

	for (copy_number = 0; copy_number < COPY_COUNT; copy_number++)
		look_at_result(machine, copy_number);

	puts("original: fix 0 is the right one, going on from there");
	look_at_result(machine, 0);
	return 0;
}
