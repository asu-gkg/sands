/*
 * fs.h - the box's file system
 *
 * It has directories, and keeps the contents of files in blocks. All of it
 * lives in the box's memory, so whatever a program does to its files is
 * committed and checked out together with the box.
 *
 * A file or directory is known by a number.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* a name in a directory takes fewer bytes than this, as on Linux */
#define FS_NAME_SIZE	256

/* what a number stands for */
enum fs_kind {
	FS_NOTHING = 0,
	FS_FILE,
	FS_DIRECTORY,
	FS_NAMED_PIPE,	/* a name under which programs find a pipe */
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
/*
 * Makes a named pipe at @path: an entry that holds no bytes itself but
 * says which pipe (see pipe.h) programs that open it are to share.
 * Returns its number; fs_pipe_of() tells the pipe again.
 */
int fs_create_named_pipe(int start, const char *path, int pipe);
int fs_pipe_of(int number);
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

/* writes the full path of @number, starting with "/", into @path */
int fs_path_of(int number, char *path, size_t size);
/* gives the file at @old_path the path @new_path; a file there is replaced */
int fs_rename(int start, const char *old_path, const char *new_path);
/*
 * Whether file @number may be run as a program. A new file may not; a file
 * copied in from the machine is as it was there.
 */
bool fs_is_executable(int number);
void fs_set_executable(int number, bool is_executable);
/* when the content of @number last changed, in nanoseconds since 1970 */
long fs_changed_at(int number);
