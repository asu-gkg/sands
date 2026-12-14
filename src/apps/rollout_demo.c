/*
 * rollout_demo.c - three copies of one box try three different fixes at the
 * same time, and the original is left untouched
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

/* what one copy does: apply its own fix and report what code.c holds then */
static void try_fix(struct machine *machine, int copy_number)
{
	const char *fix = fixes[copy_number];

	type_command(machine, fix);
	printf("copy %d:   $ %s\n          code.c: %s", copy_number, fix,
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

	printf("original: code.c: %s", type_command(machine, "cat code.c"));
	return 0;
}
