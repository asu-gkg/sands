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
