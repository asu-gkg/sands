/*
 * test_shell.c - the machine's own shell runs a script in the box: commands,
 * pipes, redirection, a loop; and what it did to files rolls back
 *
 * Uses busybox, whose one program acts as "sh", "cat", "grep" and so on
 * depending on the name it is started under. Skipped if it is missing.
 * Run it from the top directory of the project, after "make".
 */

#include <stdio.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>

#define BUSYBOX	"/usr/bin/busybox"

static const char *const names[] = {
	"/bin/sh", "/bin/cat", "/bin/grep", "/bin/wc", "/bin/ls", "/bin/sort",
	"/bin/head", "/bin/rm",
};

/* runs "sh -c @script" in the box until it has finished */
static void shell(const char *script)
{
	const char *arguments[3] = { "sh", "-c", script };

	printf("$ %s\n", script);
	fflush(stdout);
	if (box_start_with("/bin/sh", 3, arguments) < 0)
		puts("could not start the shell");
	while (box_run())
		;
}

int main(void)
{
	struct snap *snap_with_notes;
	size_t i;

	if (access(BUSYBOX, X_OK) != 0) {
		puts("skipped: there is no " BUSYBOX);
		return 0;
	}
	box_init();
	import_program(BUSYBOX);
	fs_create_directory(FS_TOP, "/bin");
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		import_from_host(BUSYBOX, names[i]);

	shell("for n in one two three; do echo $n >> /notes; done; ls /");
	shell("cat /notes | grep t | wc -l");
	shell("count=$(cat /notes | wc -l); echo \"$count lines in notes\"");
	snap_with_notes = box_commit();

	shell("rm /notes; ls /");
	puts("[checkout]");
	box_checkout(snap_with_notes);
	shell("cat /notes | sort | head -2");
	return 0;
}
