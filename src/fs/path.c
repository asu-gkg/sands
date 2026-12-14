/*
 * path.c - finding files by their path
 *
 * A path is a row of names separated by "/". Looking it up means starting
 * at the top directory and stepping into one name after the other.
 */

#include <errno.h>
#include <string.h>

#include "internal.h"

/* fs_init - sets up an empty file system: the inode table, then the blocks */
void fs_init(void *area, size_t size)
{
	size_t table_size = inode_table_size();
	int top;

	/* let the blocks start at a multiple of the block size */
	table_size = table_size + BLOCK_SIZE - table_size % BLOCK_SIZE;
	inode_table_init(area);
	blocks_init((char *)area + table_size, size - table_size);

	/* the first inode handed out is number 1, FS_TOP: the top directory */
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

/* returns the directory a walk along @path begins in */
static int first_directory(int start, const char *path)
{
	if (path[0] == '/')
		return FS_TOP;
	return start;
}

/* fs_lookup - returns the number of the file or directory at @path */
int fs_lookup(int start, const char *path)
{
	char name[FS_NAME_SIZE];
	int number = first_directory(start, path);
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

/*
 * Finds the directory that holds the last name of @path, and copies that
 * last name to @last_name. Returns the directory's number.
 */
static int lookup_holder(int start, const char *path, char *last_name)
{
	char name[FS_NAME_SIZE];
	int directory = first_directory(start, path);
	int found = next_name(&path, last_name);

	if (found < 0)
		return found;
	if (found == 0)
		return -EEXIST;		/* the path is the top directory */

	for (;;) {
		found = next_name(&path, name);
		if (found < 0)
			return found;
		if (found == 0)
			break;
		/* there is a further name, so the last one was a directory */
		directory = step_into(directory, last_name);
		if (directory < 0)
			return directory;
		strcpy(last_name, name);
	}
	if (inode_get(directory)->kind != FS_DIRECTORY)
		return -ENOTDIR;
	return directory;
}

/* makes a new, empty file or directory at @path and returns its number */
static int create(int start, const char *path, int kind)
{
	char name[FS_NAME_SIZE];
	int holder = lookup_holder(start, path, name);
	int number;

	if (holder < 0)
		return holder;
	if (step_into(holder, name) > 0)
		return -EEXIST;		/* "that already exists" */

	number = inode_alloc(kind);
	if (number < 0)
		return number;
	inode_get(number)->parent = holder;
	dir_add(holder, name, number);
	return number;
}

int fs_create_file(int start, const char *path)
{
	return create(start, path, FS_FILE);
}

int fs_create_directory(int start, const char *path)
{
	return create(start, path, FS_DIRECTORY);
}

int fs_create_named_pipe(int start, const char *path, int pipe)
{
	int number = create(start, path, FS_NAMED_PIPE);

	if (number >= 0)
		inode_get(number)->pipe = pipe;
	return number;
}

int fs_pipe_of(int number)
{
	return inode_get(number)->pipe;
}

/* fs_delete - removes the file, or the empty directory, at @path */
int fs_delete(int start, const char *path)
{
	char name[FS_NAME_SIZE];
	size_t position = 0;
	int holder = lookup_holder(start, path, name);
	int number;

	if (holder < 0)
		return holder;
	number = dir_find(holder, name);
	if (number < 0)
		return number;
	if (inode_get(number)->kind == FS_DIRECTORY &&
	    dir_next(number, &position, name) != 0)
		return -ENOTEMPTY;	/* "that directory is not empty" */

	dir_remove(holder, name);
	inode_free(number);
	return 0;
}

/* fs_kind_of - whether @number is a file, a directory, or nothing */
enum fs_kind fs_kind_of(int number)
{
	return inode_get(number)->kind;
}

/* fs_size_of - how many bytes file @number holds */
size_t fs_size_of(int number)
{
	return inode_get(number)->size;
}

/* fs_read_at - reads up to @count bytes of file @number, from @offset on */
long fs_read_at(int number, void *buffer, size_t count, size_t offset)
{
	if (inode_get(number)->kind != FS_FILE)
		return -EISDIR;		/* "that is a directory" */
	return inode_read(number, buffer, count, offset);
}

/* fs_write_at - writes @count bytes into file @number, from @offset on */
long fs_write_at(int number, const void *buffer, size_t count, size_t offset)
{
	if (inode_get(number)->kind != FS_FILE)
		return -EISDIR;
	return inode_write(number, buffer, count, offset);
}

/* fs_set_size - makes file @number hold exactly @size bytes */
int fs_set_size(int number, size_t size)
{
	if (inode_get(number)->kind != FS_FILE)
		return -EISDIR;
	inode_set_size(number, size);
	return 0;
}

/* fs_next_entry - walks the names in directory @directory */
int fs_next_entry(int directory, size_t *position, char *name)
{
	if (inode_get(directory)->kind != FS_DIRECTORY)
		return -ENOTDIR;
	return dir_next(directory, position, name);
}

/* adds the path of file or directory @number to the end of @path */
static int append_path_of(int number, char *path, size_t size)
{
	char name[FS_NAME_SIZE];
	int holder = inode_get(number)->parent;
	int result;

	if (number == FS_TOP)
		return 0;	/* the top directory adds nothing */

	/* first the path of the directory it is in, then its own name */
	result = append_path_of(holder, path, size);
	if (result < 0)
		return result;
	if (!dir_name_of(holder, number, name))
		return -ENOENT;
	if (strlen(path) + 1 + strlen(name) + 1 > size)
		return -ERANGE;		/* "the result does not fit" */
	strcat(path, "/");
	strcat(path, name);
	return 0;
}

/* fs_path_of - writes the full path of file or directory @number */
int fs_path_of(int number, char *path, size_t size)
{
	int result;

	if (size < 2)
		return -ERANGE;
	path[0] = '\0';
	result = append_path_of(number, path, size);
	if (result < 0)
		return result;
	if (path[0] == '\0')
		strcpy(path, "/");
	return 0;
}

/* fs_rename - gives the file at @old_path the path @new_path instead */
int fs_rename(int start, const char *old_path, const char *new_path)
{
	char old_name[FS_NAME_SIZE], new_name[FS_NAME_SIZE];
	int old_holder = lookup_holder(start, old_path, old_name);
	int new_holder = lookup_holder(start, new_path, new_name);
	int number, replaced;

	if (old_holder < 0)
		return old_holder;
	if (new_holder < 0)
		return new_holder;
	number = dir_find(old_holder, old_name);
	if (number < 0)
		return number;

	/* a file already at the new path is replaced */
	replaced = dir_find(new_holder, new_name);
	if (replaced == number)
		return 0;
	if (replaced > 0) {
		if (inode_get(replaced)->kind == FS_DIRECTORY)
			return -EISDIR;
		dir_remove(new_holder, new_name);
		inode_free(replaced);
	}

	dir_remove(old_holder, old_name);
	dir_add(new_holder, new_name, number);
	inode_get(number)->parent = new_holder;
	return 0;
}

/* fs_is_executable - whether file @number may be run as a program */
bool fs_is_executable(int number)
{
	return inode_get(number)->is_executable;
}

void fs_set_executable(int number, bool is_executable)
{
	inode_get(number)->is_executable = is_executable;
}

/* fs_changed_at - when @number last changed, in nanoseconds since 1970 */
long fs_changed_at(int number)
{
	return inode_get(number)->changed_at;
}
