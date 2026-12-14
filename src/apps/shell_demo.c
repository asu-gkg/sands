/*
 * shell_demo.c - an agent works inside a box through a shell, makes a
 * mistake, and rolls the box back
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/shell.h>
#include <sands/thread.h>

#define COMMAND_SIZE	128

/* everything inside the box: its files, and a terminal to talk through */
struct machine {
	struct filesystem	fs;
	char			command[COMMAND_SIZE];	   /* from the agent */
	char			output[SHELL_OUTPUT_SIZE]; /* from the shell */
};

/* pauses the shell and hands control to the agent, which types a command */
static void wait_for_command(void)
{
	thread_yield();
}

/* the guest: a shell that runs one command each time the box is run */
static void shell_program(void)
{
	struct machine *machine = box_mem();

	for (;;) {
		wait_for_command();
		shell_run_command(&machine->fs, machine->command,
				  machine->output);
	}
}

/* the agent: types @command into the box and prints what comes back */
static void type_command(struct machine *machine, const char *command)
{
	strcpy(machine->command, command);
	box_run();
	printf("$ %s\n%s", command, machine->output);
}

int main(void)
{
	struct machine *machine;
	struct snap *snap_before_mistake;

	box_init();
	thread_spawn(shell_program);
	machine = box_mem();
	box_run();	/* the shell starts, then stops to wait for a command */

	type_command(machine, "echo fix the parser > todo.txt");
	type_command(machine, "echo int main(void) > code.c");
	type_command(machine, "ls");

	puts("[commit]");
	snap_before_mistake = box_commit();

	type_command(machine, "rm code.c");
	type_command(machine, "ls");

	puts("[checkout]");
	box_checkout(snap_before_mistake);

	type_command(machine, "ls");
	type_command(machine, "cat code.c");
	return 0;
}
