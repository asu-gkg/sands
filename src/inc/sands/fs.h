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
