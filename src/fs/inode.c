/*
 * inode.c - files as records that point to blocks of content
 */

#include <errno.h>
#include <string.h>

#include "internal.h"

/* INODE_COUNT inodes; number 0 is never used, so 0 can mean "no file" */
static struct inode *table;

size_t inode_table_size(void)
{
	return INODE_COUNT * sizeof(struct inode);
}

void inode_table_init(void *memory)
{
	table = memory;
}

struct inode *inode_get(int number)
{
	return &table[number];
}

/* inode_alloc - returns the number of a new, empty inode of @kind */
int inode_alloc(int kind)
{
	int number;

	for (number = 1; number < INODE_COUNT; number++) {
		if (table[number].kind != FS_NOTHING)
			continue;
		memset(&table[number], 0, sizeof(struct inode));
		table[number].kind = kind;
		return number;
	}
	return -ENOSPC;		/* "no space left" */
}

/*
 * Returns the place where @inode keeps the number of its @index-th block of
 * content: among the direct blocks, or in the block of further numbers.
 * With @create, that block of further numbers is made if it is missing.
 * Returns NULL if there is no such place.
 */
static int *block_number_place(struct inode *inode, size_t index, bool create)
{
	int *further_numbers;
	int new_block;

	if (index < DIRECT_BLOCK_COUNT)
		return &inode->direct_blocks[index];

	index = index - DIRECT_BLOCK_COUNT;
	if (index >= NUMBERS_PER_BLOCK)
		return NULL;	/* a file cannot be that large */

	if (inode->more_blocks == 0) {
		if (!create)
			return NULL;
		new_block = block_alloc();
		if (new_block < 0)
			return NULL;
		inode->more_blocks = new_block;
	}
	further_numbers = block_address(inode->more_blocks);
	return &further_numbers[index];
}
