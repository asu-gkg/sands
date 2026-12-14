/*
 * index.c - looking up what a page held at a snapshot
 */

#include <string.h>

#include <sands/shared.h>

#include "index.h"

/* a page number is taken 9 bits at a time: enough levels for 512 GB */
#define SLOT_COUNT	512
#define LEVEL_COUNT	3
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
	return (page_number >> (9 * level)) % SLOT_COUNT;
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

void index_drop(struct index_node *root)
{
	drop_node(root, ROOT_LEVEL);
}
