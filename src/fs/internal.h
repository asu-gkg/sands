/*
 * internal.h - how the file system is put together; for its own files only
 *
 * Every file and directory has an "inode": a small record saying what it
 * is, how many bytes it holds, and which blocks hold them. The inodes sit
 * in one table, and a file's number is its place in that table.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <sands/blocks.h>
#include <sands/fs.h>

#define INODE_COUNT		131072
#define DIRECT_BLOCK_COUNT	12
#define NUMBERS_PER_BLOCK	(BLOCK_SIZE / sizeof(int))

struct inode {
	int	kind;		/* an fs_kind; FS_NOTHING if not in use */
	int	parent;		/* for a directory: the directory it is in */
	size_t	size;		/* how many bytes it holds */
	int	pipe;		/* for a named pipe: which pipe it names */
	bool	is_executable;	/* for a file: it may be run as a program */
	/* when its content last changed, in nanoseconds since 1970 */
	long	changed_at;
	/* the blocks holding its first bytes; 0 where none was needed yet */
	int	direct_blocks[DIRECT_BLOCK_COUNT];
	/* a block holding the numbers of the blocks after those, or 0 */
	int	more_blocks;
	/*
	 * For the blocks after those: a block holding the numbers of further
	 * blocks of numbers, or 0. This lets a file reach about 4 GB.
	 */
	int	many_more_blocks;
};

/* how many bytes the table needs, and where it is (all zeroes at first) */
size_t inode_table_size(void);
void inode_table_init(void *memory);

struct inode *inode_get(int number);
/* returns the number of a new, empty inode of @kind, or -ENOSPC */
int inode_alloc(int kind);
/* gives back the inode and every block it holds */
void inode_free(int number);

/* reading and writing a range of bytes; both return how many bytes */
long inode_read(int number, void *buffer, size_t count, size_t offset);
long inode_write(int number, const void *buffer, size_t count, size_t offset);
/* makes it hold exactly @size bytes, dropping what lies beyond */
void inode_set_size(int number, size_t size);

/* directories; names are shorter than FS_NAME_SIZE */
int dir_find(int directory, const char *name);
int dir_add(int directory, const char *name, int number);
int dir_remove(int directory, const char *name);
int dir_next(int directory, size_t *position, char *name);
bool dir_name_of(int directory, int number, char *name);
