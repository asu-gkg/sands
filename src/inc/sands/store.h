/*
 * store.h - where the contents of pages are kept
 *
 * The store keeps each distinct page content only once. Putting in a content
 * that is already there gives back the same stored page, so two snapshots
 * that hold identical pages share one copy.
 *
 * A stored page is kept for as long as someone holds it. Every store_put()
 * is one hold; store_drop() gives one back.
 *
 * The store is in shared memory: the box and all its copies use the same
 * one. Hold the shared lock around store_put() and store_drop().
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

struct stored_page;

/* sets up an empty store; call it once, after shared_init() */
void store_init(void);

/*
 * Keeps the MEMORY_PAGE_SIZE bytes at @content and returns the stored page.
 * Returns NULL if that would take the store over its limit.
 */
struct stored_page *store_put(const void *content);
/*
 * store_put() in two parts, so that the first can be done without the
 * lock: store_hash_content() works out the hash of @content, and
 * store_put_hashed() stores @content, given that hash.
 */
uint64_t store_hash_content(const void *content);
struct stored_page *store_put_hashed(const void *content, uint64_t hash);
/* gives back one hold on @page; it is freed when no hold is left */
void store_drop(struct stored_page *page);
/* the bytes of a stored page */
const char *store_content(const struct stored_page *page);

/*
 * Every stored page has a hash: a number computed from its bytes. Equal
 * pages have equal hashes, on any machine, so the hash can stand for the
 * page when snapshots travel between machines.
 */
uint64_t store_hash_of(const struct stored_page *page);
/* returns the stored page with this hash, held once more; or NULL */
struct stored_page *store_find(uint64_t hash);
/* how many bytes the store holds now */
size_t store_size(void);
/* sets the most bytes the store may hold; 0, the default, means no limit */
void store_set_limit(size_t bytes);
