/*
 * path.c - finding files by their path
 *
 * A path is a row of names separated by "/". Looking it up means starting
 * at the top directory and stepping into one name after the other.
 */

#include <errno.h>
#include <string.h>

#include "internal.h"

/* the top directory always has this number */
#define TOP_DIRECTORY	1

/* fs_init - sets up an empty file system: the inode table, then the blocks */
void fs_init(void *area, size_t size)
{
	size_t table_size = inode_table_size();
	int top;

	/* let the blocks start at a multiple of the block size */
	table_size = table_size + BLOCK_SIZE - table_size % BLOCK_SIZE;
	inode_table_init(area);
	blocks_init((char *)area + table_size, size - table_size);

	/* the first inode handed out is number 1: the top directory */
	top = inode_alloc(FS_DIRECTORY);
	inode_get(top)->parent = top;
}

/*
 * Takes the next name off the front of *@path and copies it to @name.
 * Returns 1 if there was a name, 0 if the path has no names left, and
 * -ENAMETOOLONG if the name is longer than a directory can hold.
 */
static int next_name(const char **path, char *name)
{
	const char *start = *path;
	size_t length = 0;

	while (*start == '/')
		start = start + 1;
	if (*start == '\0')
		return 0;

	while (start[length] != '/' && start[length] != '\0')
		length = length + 1;
	if (length >= FS_NAME_SIZE)
		return -ENAMETOOLONG;

	memcpy(name, start, length);
	name[length] = '\0';
	*path = start + length;
	return 1;
}

/* returns what @name stands for inside @directory */
static int step_into(int directory, const char *name)
{
	if (inode_get(directory)->kind != FS_DIRECTORY)
		return -ENOTDIR;	/* "that is not a directory" */
	if (strcmp(name, ".") == 0)
		return directory;
	if (strcmp(name, "..") == 0)
		return inode_get(directory)->parent;
	return dir_find(directory, name);
}

/* fs_lookup - returns the number of the file or directory at @path */
int fs_lookup(const char *path)
{
	char name[FS_NAME_SIZE];
	int number = TOP_DIRECTORY;
	int found;

	for (;;) {
		found = next_name(&path, name);
		if (found < 0)
			return found;
		if (found == 0)
			return number;
		number = step_into(number, name);
		if (number < 0)
			return number;
	}
}
