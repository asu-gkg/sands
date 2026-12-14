/*
 * blocks.c - equal-sized blocks of the box's memory, handed out and returned
 *
 * Block 0 holds the bookkeeping and is never handed out, so 0 can stand for
 * "no block". A returned block is put on a list: its first bytes hold the
 * number of the block returned before it.
 */

#include <string.h>

#include <sands/blocks.h>

struct bookkeeping {
	int	block_count;	/* how many blocks there are, block 0 included */
	int	never_used;	/* blocks from this number up were never used */
	int	last_returned;	/* the head of the list of returned blocks */
};

static struct bookkeeping *books;	/* at the start of block 0 */

/* blocks_init - sets up the blocks in the memory at @area */
void blocks_init(void *area, size_t size)
{
	books = area;
	books->block_count = size / BLOCK_SIZE;
	books->never_used = 1;
	books->last_returned = 0;
}

/* block_address - where block @block_number is in memory */
void *block_address(int block_number)
{
	return (char *)books + (size_t)block_number * BLOCK_SIZE;
}

/* block_alloc - returns the number of a block full of zeroes, or -1 */
int block_alloc(void)
{
	int block_number = books->last_returned;
	int *next_on_list;

	if (block_number != 0) {
		/* reuse a returned block: take it off the list and clear it */
		next_on_list = block_address(block_number);
		books->last_returned = *next_on_list;
		memset(block_address(block_number), 0, BLOCK_SIZE);
		return block_number;
	}

	if (books->never_used >= books->block_count)
		return -1;
	/* a block that was never used is still all zeroes */
	block_number = books->never_used;
	books->never_used = books->never_used + 1;
	return block_number;
}

/* block_free - puts block @block_number on the list of returned blocks */
void block_free(int block_number)
{
	int *next_on_list = block_address(block_number);

	*next_on_list = books->last_returned;
	books->last_returned = block_number;
}
