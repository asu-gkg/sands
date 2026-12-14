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

/* one step of reading or writing: the part that falls into a single block */
struct piece {
	size_t	block_index;	/* which of the file's blocks */
	size_t	start;		/* where in that block the part begins */
	size_t	length;
};

/* returns the piece that starts at byte @position and is at most @most long */
static struct piece piece_at(size_t position, size_t most)
{
	struct piece piece;

	piece.block_index = position / BLOCK_SIZE;
	piece.start = position % BLOCK_SIZE;
	piece.length = BLOCK_SIZE - piece.start;
	if (piece.length > most)
		piece.length = most;
	return piece;
}

/* inode_read - copies up to @count bytes found at @offset into @buffer */
long inode_read(int number, void *buffer, size_t count, size_t offset)
{
	struct inode *inode = inode_get(number);
	char *destination = buffer;
	struct piece piece;
	size_t done = 0;
	int *place;

	if (offset >= inode->size)
		return 0;
	if (count > inode->size - offset)
		count = inode->size - offset;

	while (done < count) {
		piece = piece_at(offset + done, count - done);
		place = block_number_place(inode, piece.block_index, false);
		if (place == NULL || *place == 0) {
			/* nothing was ever written here: it reads as zeroes */
			memset(destination + done, 0, piece.length);
		} else {
			memcpy(destination + done,
			       (char *)block_address(*place) + piece.start,
			       piece.length);
		}
		done = done + piece.length;
	}
	return done;
}

/* inode_write - copies @count bytes from @buffer to @offset, growing it */
long inode_write(int number, const void *buffer, size_t count, size_t offset)
{
	struct inode *inode = inode_get(number);
	const char *source = buffer;
	struct piece piece;
	size_t done = 0;
	int *place;

	while (done < count) {
		piece = piece_at(offset + done, count - done);
		place = block_number_place(inode, piece.block_index, true);
		if (place != NULL && *place == 0)
			*place = block_alloc();
		if (place == NULL || *place < 0) {
			if (place != NULL)
				*place = 0;
			break;	/* out of room: report what was written */
		}
		memcpy((char *)block_address(*place) + piece.start,
		       source + done, piece.length);
		done = done + piece.length;
	}

	if (offset + done > inode->size)
		inode->size = offset + done;
	if (done == 0 && count > 0)
		return -ENOSPC;
	return done;
}
