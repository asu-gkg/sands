/*
 * inode.c - files as records that point to blocks of content
 */

#include <errno.h>
#include <string.h>
#include <time.h>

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
 * @place holds the number of a block that is itself full of block numbers.
 * Returns those numbers. With @create, the block is made if it is missing.
 * Returns NULL if there is no such block.
 */
static int *numbers_at(int *place, bool create)
{
	int new_block;

	if (*place == 0) {
		if (!create)
			return NULL;
		new_block = block_alloc();
		if (new_block < 0)
			return NULL;
		*place = new_block;
	}
	return block_address(*place);
}

/*
 * Returns the place where @inode keeps the number of its @index-th block of
 * content. The first few are listed in the inode itself; the next ones in
 * one block of numbers; the rest in blocks of numbers that are themselves
 * listed in a block of numbers. Returns NULL if there is no such place.
 */
static int *block_number_place(struct inode *inode, size_t index, bool create)
{
	int *numbers;

	if (index < DIRECT_BLOCK_COUNT)
		return &inode->direct_blocks[index];

	index = index - DIRECT_BLOCK_COUNT;
	if (index < NUMBERS_PER_BLOCK) {
		numbers = numbers_at(&inode->more_blocks, create);
		if (numbers == NULL)
			return NULL;
		return &numbers[index];
	}

	index = index - NUMBERS_PER_BLOCK;
	if (index >= NUMBERS_PER_BLOCK * NUMBERS_PER_BLOCK)
		return NULL;	/* a file cannot be that large */
	numbers = numbers_at(&inode->many_more_blocks, create);
	if (numbers == NULL)
		return NULL;
	numbers = numbers_at(&numbers[index / NUMBERS_PER_BLOCK], create);
	if (numbers == NULL)
		return NULL;
	return &numbers[index % NUMBERS_PER_BLOCK];
}

/* notes that the content of @inode changes now */
static void note_change(struct inode *inode)
{
	struct timespec now;

	clock_gettime(CLOCK_REALTIME, &now);
	inode->changed_at = now.tv_sec * 1000000000L + now.tv_nsec;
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
	note_change(inode);
	if (done == 0 && count > 0)
		return -ENOSPC;
	return done;
}

/* gives back the block whose number is kept at @place, if there is one */
static void free_block_at(int *place)
{
	if (place == NULL || *place == 0)
		return;
	block_free(*place);
	*place = 0;
}

/* gives back the blocks of numbers used for the far end of a large file */
static void free_number_blocks(struct inode *inode)
{
	int *numbers = numbers_at(&inode->many_more_blocks, false);
	size_t i;

	if (numbers == NULL)
		return;
	for (i = 0; i < NUMBERS_PER_BLOCK; i++)
		free_block_at(&numbers[i]);
	free_block_at(&inode->many_more_blocks);
}

/* inode_set_size - makes it hold exactly @size bytes */
void inode_set_size(int number, size_t size)
{
	struct inode *inode = inode_get(number);
	size_t blocks_kept = size / BLOCK_SIZE;
	size_t blocks_had = inode->size / BLOCK_SIZE + 1;
	size_t used_in_last = size % BLOCK_SIZE;
	size_t index;
	int *place;
	char *last_block;

	/* the last block kept may be used only in part: clear the rest */
	if (used_in_last != 0) {
		place = block_number_place(inode, blocks_kept, false);
		if (place != NULL && *place != 0 && size < inode->size) {
			last_block = block_address(*place);
			memset(last_block + used_in_last, 0,
			       BLOCK_SIZE - used_in_last);
		}
		blocks_kept = blocks_kept + 1;
	}

	for (index = blocks_kept; index < blocks_had; index++)
		free_block_at(block_number_place(inode, index, false));
	/* the blocks of numbers go once the blocks they list are gone */
	if (blocks_kept <= DIRECT_BLOCK_COUNT)
		free_block_at(&inode->more_blocks);
	if (blocks_kept <= DIRECT_BLOCK_COUNT + NUMBERS_PER_BLOCK)
		free_number_blocks(inode);
	inode->size = size;
	note_change(inode);
}

/* inode_free - gives back the inode and every block it holds */
void inode_free(int number)
{
	inode_set_size(number, 0);
	inode_get(number)->kind = FS_NOTHING;
}
