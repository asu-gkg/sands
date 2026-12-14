/*
 * rollout_demo.c - three copies of one box try three different fixes at the
 * same time, and the original is left untouched
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/shell.h>
#include <sands/thread.h>

/* everything inside the box: its files, and a terminal to talk through */
struct machine {
	struct filesystem	fs;
	char			command[128];
	char			output[SHELL_OUTPUT_SIZE];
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

int main(void)
{
	struct machine *machine;

	box_init();
	thread_spawn(shell_program);
	machine = box_mem();
	box_run();

	type_command(machine, "echo return 0; > code.c");
	printf("original: code.c: %s", type_command(machine, "cat code.c"));
	return 0;
}
