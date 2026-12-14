/*
 * fs.h - a tiny file system that fits in one block of memory
 *
 * It contains no pointers and needs no setup: a block of zeroes is an empty
 * file system. Put it in a box's memory and it is committed and checked out
 * together with the box.
 */

#pragma once

#include <stdbool.h>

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

/*
 * Paths look like "/notes/todo.txt" and always start from the top directory,
 * "/". The functions below return a negative error number when they fail,
 * for example -ENOENT if there is no such file.
 */

/* returns the number of the file or directory at @path */
int fs_lookup(const char *path);
/* makes a new, empty file at @path and returns its number */
int fs_create_file(const char *path);
/* makes a new, empty directory at @path and returns its number */
int fs_create_directory(const char *path);
/* removes the file, or the empty directory, at @path; returns 0 */
int fs_delete(const char *path);
