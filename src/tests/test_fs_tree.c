/*
 * test_fs_tree.c - the file system has directories and files of any length,
 * and all of it is committed and checked out with the box
 */

#include <stdio.h>
#include <string.h>

#include <sands/box.h>
#include <sands/fs.h>

/* prints the names in the directory at @path */
static void list(const char *path)
{
	char name[FS_NAME_SIZE];
	size_t position = 0;
	int directory = fs_lookup(FS_TOP, path);

	printf("%-10s holds:", path);
	while (fs_next_entry(directory, &position, name) > 0)
		printf(" %s", name);
	printf("\n");
}

int main(void)
{
	static char long_text[100000];
	static char read_back[100000];
	struct snap *snap;
	int notes, big;

	box_init();
	fs_create_directory(FS_TOP, "/project");
	notes = fs_create_file(FS_TOP, "/project/notes.txt");
	fs_write_at(notes, "fix the parser", 14, 0);

	/* a file much longer than one block */
	memset(long_text, 'x', sizeof(long_text));
	big = fs_create_file(FS_TOP, "/project/big.bin");
	fs_write_at(big, long_text, sizeof(long_text), 0);
	fs_read_at(big, read_back, sizeof(read_back), 0);
	if (memcmp(long_text, read_back, sizeof(long_text)) == 0)
		printf("big.bin: %zu bytes, read back ok\n", fs_size_of(big));
	else
		printf("big.bin: read back WRONG\n");
	list("/project");

	snap = box_commit();
	fs_delete(FS_TOP, "/project/big.bin");
	fs_delete(FS_TOP, "/project/notes.txt");
	printf("after deleting both: lookup of notes.txt gives %d\n",
	       fs_lookup(FS_TOP, "/project/notes.txt"));
	list("/project");

	box_checkout(snap);
	puts("after checkout:");
	list("/project");
	printf("deleting a directory that is not empty gives %d\n",
	       fs_delete(FS_TOP, "/project"));
	return 0;
}
