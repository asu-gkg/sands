/*
 * test_git.c - the machine's own git works on a repository inside the box,
 * and the repository rolls back with the box
 *
 * Skipped if there is no /usr/bin/git. Run it from the top directory.
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>

#define GIT	"/usr/bin/git"

/* runs git in the box with the given arguments, until it exits */
static void git(const char *first, const char *second, const char *third)
{
	const char *arguments[12] = {
		"git", "-C", "/repo", "--no-pager",
		"-c", "user.name=agent", "-c", "user.email=agent@box",
		first, second, third,
	};
	int count = 9;

	if (second != NULL)
		count = 10;
	if (third != NULL)
		count = 11;
	printf("$ git %s\n", first);
	fflush(stdout);
	if (box_start_with(GIT, count, arguments) < 0)
		puts("could not start git");
	while (box_run())
		;
}

/* the agent's side: puts @text into the file at @path in the box */
static void write_file(const char *path, const char *text)
{
	int number = fs_lookup(FS_TOP, path);

	if (number < 0)
		number = fs_create_file(FS_TOP, path);
	fs_set_size(number, 0);
	fs_write_at(number, text, strlen(text), 0);
}

int main(void)
{
	struct snap *snap_after_commit;

	if (access(GIT, X_OK) != 0) {
		puts("skipped: there is no " GIT);
		return 0;
	}
	box_init();
	import_program(GIT);
	fs_create_directory(FS_TOP, "/repo");

	git("init", "-q", NULL);
	write_file("/repo/calc.py", "def add(a, b):\n    return a - b\n");
	git("add", "calc.py", NULL);
	git("commit", "-qm", "first version");
	snap_after_commit = box_commit();

	write_file("/repo/calc.py", "def add(a, b):\n    return a + b\n");
	git("diff", "--stat", NULL);
	git("commit", "-qam", "fix the sign");
	git("log", "--oneline", NULL);

	puts("[checkout of the box, to just after the first commit]");
	box_checkout(snap_after_commit);
	git("log", "--oneline", NULL);
	git("status", "--short", NULL);
	return 0;
}
