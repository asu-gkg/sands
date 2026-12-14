/*
 * index.h - for snap.c: looking up what a page held at a snapshot
 *
 * An index records, for every page of the memory, the stored page that
 * holds its content, or that it is all zeroes. It is a tree, built like
 * the page tables of a processor: a page's number, taken a few bits at a
 * time, leads from the root down to the entry for that page.
 *
 * The index of a snapshot differs from its parent's only where pages
 * changed. The two share every part of the tree that is the same, so a
 * new index costs as much as the changes, not as much as the memory.
 *
 * Indexes live in shared memory; the caller must hold the lock. An index
 * points to stored pages but does not hold them: the snapshots do.
 */

#pragma once

#include <stddef.h>

#include <sands/store.h>

struct index_node;

/* an index is known by its root; NULL is the index of "all zeroes" */

/* the stored page of page @page_number, or NULL if the page is all zeroes */
struct stored_page *index_get(const struct index_node *root,
			      size_t page_number);

/*
 * Changes the index *@root so that page @page_number has the content
 * @page (NULL: all zeroes). Parts of the tree that other indexes share
 * are copied first, so only this index changes.
 *
 * @maker says who is building this index: a number that no other builder
 * uses, from index_new_maker(). Nodes made in this building are changed
 * in place; all others are copied.
 */
void index_set(struct index_node **root, size_t page_number,
	       struct stored_page *page, unsigned long maker);
/* @counter is one number in shared memory that all processes use */
unsigned long index_new_maker(unsigned long *counter);

/*
 * Finds the pages whose content differs between the indexes @first and
 * @second, adds their numbers to the @count already in @page_numbers, and
 * returns the new count. Parts that the two trees share are skipped
 * whole, so the work follows how much differs.
 */
size_t index_list_differences(const struct index_node *first,
			      const struct index_node *second,
			      size_t *page_numbers, size_t count);

/* one more thing uses the index @root: returns @root, to keep */
struct index_node *index_share(struct index_node *root);
/* one thing stopped using it; frees what nothing else uses */
void index_drop(struct index_node *root);
