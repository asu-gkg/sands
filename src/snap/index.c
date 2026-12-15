/*
 * index.c - looking up what a page held at a snapshot
 */

#include <string.h>

#include <sands/shared.h>

#include "index.h"

/*
 * A page number is taken 6 bits at a time, on 4 levels: enough for 64 GB.
 * Small nodes matter: a snapshot copies every node on the way to a page
 * it changed, and the changed pages are scattered. With nodes of 512
 * slots the indexes took more memory than the pages they pointed to.
 */
#define SLOT_BITS	6
#define LEVEL_COUNT	4
#define SLOT_COUNT	(1 << SLOT_BITS)
#define LEAF_LEVEL	0
#define ROOT_LEVEL	(LEVEL_COUNT - 1)

struct index_node {
	int		holder_count;	/* roots kept, and nodes pointing here */
	unsigned long	maker;		/* who may still change it: index_set() */
	/* nodes one level down; in a leaf, stored pages; NULL: all zeroes */
	void		*slots[SLOT_COUNT];
};

/* which slot of a node at @level the way to page @page_number takes */
static size_t slot_of(size_t page_number, int level)
{
	return (page_number >> (SLOT_BITS * level)) % SLOT_COUNT;
}

struct stored_page *index_get(const struct index_node *root,
			      size_t page_number)
{
	const struct index_node *node = root;
	int level;

	for (level = ROOT_LEVEL; level > LEAF_LEVEL && node != NULL; level--)
		node = node->slots[slot_of(page_number, level)];
	if (node == NULL)
		return NULL;
	return node->slots[slot_of(page_number, LEAF_LEVEL)];
}

struct index_node *index_share(struct index_node *root)
{
	if (root != NULL)
		root->holder_count = root->holder_count + 1;
	return root;
}

/* one holder of @node, which is at @level, is gone */
static void drop_node(struct index_node *node, int level)
{
	size_t slot;

	if (node == NULL)
		return;
	node->holder_count = node->holder_count - 1;
	if (node->holder_count > 0)
		return;
	/* nothing uses it: it stops using the nodes below it, and goes */
	for (slot = 0; slot < SLOT_COUNT && level > LEAF_LEVEL; slot++)
		drop_node(node->slots[slot], level - 1);
	shared_free(node);
}

unsigned long index_new_maker(unsigned long *counter)
{
	*counter = *counter + 1;
	return *counter;
}

/* a new node at @level that holds what @node holds; @node may be NULL */
static struct index_node *copy_node(const struct index_node *node, int level,
				    unsigned long maker)
{
	struct index_node *copy = shared_alloc(sizeof(*copy));
	size_t slot;

	copy->holder_count = 1;
	copy->maker = maker;
	if (node == NULL)
		return copy;
	memcpy(copy->slots, node->slots, sizeof(copy->slots));
	/* the nodes below are now pointed to from one more place */
	for (slot = 0; slot < SLOT_COUNT && level > LEAF_LEVEL; slot++)
		index_share(copy->slots[slot]);
	return copy;
}

/*
 * Returns a node that @maker may change, for the place where @node is
 * now: @node itself if this maker made it, otherwise a copy, which
 * takes over that place from @node.
 */
static struct index_node *own_node(struct index_node *node, int level,
				   unsigned long maker)
{
	struct index_node *copy;

	if (node != NULL && node->maker == maker)
		return node;
	copy = copy_node(node, level, maker);
	drop_node(node, level);
	return copy;
}

void index_set(struct index_node **root, size_t page_number,
	       struct stored_page *page, unsigned long maker)
{
	struct index_node *node;
	void **slot;
	int level;

	*root = own_node(*root, ROOT_LEVEL, maker);
	node = *root;
	for (level = ROOT_LEVEL; level > LEAF_LEVEL; level--) {
		slot = &node->slots[slot_of(page_number, level)];
		*slot = own_node(*slot, level - 1, maker);
		node = *slot;
	}
	node->slots[slot_of(page_number, LEAF_LEVEL)] = page;
}

/* how many pages lie below one slot of a node at @level */
static size_t pages_per_slot(int level)
{
	return (size_t)1 << (SLOT_BITS * level);
}

/* the same as index_list_differences(), for two nodes at @level */
static size_t list_differences(const struct index_node *first,
			       const struct index_node *second, int level,
			       size_t first_page, size_t *page_numbers,
			       size_t count)
{
	const void *in_first, *in_second;
	size_t slot, page_number;

	for (slot = 0; slot < SLOT_COUNT; slot++) {
		in_first = first != NULL ? first->slots[slot] : NULL;
		in_second = second != NULL ? second->slots[slot] : NULL;
		if (in_first == in_second)
			continue;	/* the same below here: skip it all */
		page_number = first_page + slot * pages_per_slot(level);
		if (level == LEAF_LEVEL) {
			page_numbers[count] = page_number;
			count = count + 1;
			continue;
		}
		count = list_differences(in_first, in_second, level - 1,
					 page_number, page_numbers, count);
	}
	return count;
}

size_t index_list_differences(const struct index_node *first,
			      const struct index_node *second,
			      size_t *page_numbers, size_t count)
{
	if (first == second)
		return count;
	return list_differences(first, second, ROOT_LEVEL, 0, page_numbers,
				count);
}

void index_drop(struct index_node *root)
{
	drop_node(root, ROOT_LEVEL);
}
