/*
 * fs.h - a tiny file system that fits in one block of memory
 *
 * It contains no pointers and needs no setup: a block of zeroes is an empty
 * file system. Put it in a box's memory and it is committed and checked out
 * together with the box.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#define FS_MAX_FILES		16
#define FS_MAX_NAME_LENGTH	32
#define FS_MAX_TEXT_LENGTH	256

struct file {
	bool	in_use;
	char	name[FS_MAX_NAME_LENGTH];
	char	text[FS_MAX_TEXT_LENGTH];
};

struct filesystem {
	struct file	files[FS_MAX_FILES];
};

bool fs_write(struct filesystem *fs, const char *name, const char *text);
const char *fs_read(struct filesystem *fs, const char *name);
bool fs_remove(struct filesystem *fs, const char *name);
const char *fs_name_at(struct filesystem *fs, int index);

/*
 * The real file system. It lives in the box's memory, has directories, and
 * keeps file contents in blocks. A file or directory is known by a number.
 */

/* a name in a directory takes fewer bytes than this */
#define FS_NAME_SIZE	60

/* what a number stands for */
enum fs_kind {
	FS_NOTHING = 0,
	FS_FILE,
	FS_DIRECTORY,
};

/* sets up an empty file system in the @size bytes at @area (all zeroes) */
void fs_init(void *area, size_t size);

/* the number of the top directory, "/" */
#define FS_TOP	1

/*
 * A path such as "/notes/todo.txt" starts from the top directory. A path
 * that does not begin with "/", such as "todo.txt", starts from the
 * directory @start. The functions below return a negative error number
 * when they fail, for example -ENOENT if there is no such file.
 */

/* returns the number of the file or directory at @path */
int fs_lookup(int start, const char *path);
/* makes a new, empty file at @path and returns its number */
int fs_create_file(int start, const char *path);
/* makes a new, empty directory at @path and returns its number */
int fs_create_directory(int start, const char *path);
/* removes the file, or the empty directory, at @path; returns 0 */
int fs_delete(int start, const char *path);

/* whether @number is a file, a directory, or nothing */
enum fs_kind fs_kind_of(int number);
/* how many bytes file @number holds */
size_t fs_size_of(int number);
/* read or write @count bytes of file @number starting at byte @offset */
long fs_read_at(int number, void *buffer, size_t count, size_t offset);
long fs_write_at(int number, const void *buffer, size_t count, size_t offset);
/* makes file @number hold exactly @size bytes */
int fs_set_size(int number, size_t size);
/*
 * Walks the names in a directory. Start with *@position at 0. Each call
 * copies the next name to @name (FS_NAME_SIZE bytes) and returns its
 * number; it returns 0 when there are no more names.
 */
int fs_next_entry(int directory, size_t *position, char *name);
