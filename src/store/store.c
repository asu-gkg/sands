/*
 * store.c - where the contents of pages are kept
 *
 * Stored pages are found by a hash of their content: pages with the same
 * hash are chained together in one bucket.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <sands/memory.h>
#include <sands/store.h>

#define BUCKET_COUNT	1024

struct stored_page {
	struct stored_page	*next_in_bucket;
	uint64_t		content_hash;
	int			holder_count;
	char			content[MEMORY_PAGE_SIZE];
};

static struct stored_page *buckets[BUCKET_COUNT];
static size_t stored_size;
static size_t size_limit;	/* 0 means no limit */

/* returns a number that is the same for equal contents (the FNV-1a hash) */
static uint64_t hash_content(const void *content)
{
	const unsigned char *bytes = content;
	uint64_t hash = 14695981039346656037ULL;
	size_t i;

	for (i = 0; i < MEMORY_PAGE_SIZE; i++) {
		hash = hash ^ bytes[i];
		hash = hash * 1099511628211ULL;
	}
	return hash;
}

/* returns the stored page whose bytes equal @content, or NULL */
static struct stored_page *find_stored_page(const void *content, uint64_t hash)
{
	struct stored_page *page = buckets[hash % BUCKET_COUNT];

	while (page != NULL) {
		if (page->content_hash == hash &&
		    memcmp(page->content, content, MEMORY_PAGE_SIZE) == 0)
			return page;
		page = page->next_in_bucket;
	}
	return NULL;
}

/* store_put - keeps @content, sharing the copy if it is already stored */
struct stored_page *store_put(const void *content)
{
	uint64_t hash = hash_content(content);
	struct stored_page *page = find_stored_page(content, hash);

	if (page == NULL) {
		if (size_limit != 0 &&
		    stored_size + MEMORY_PAGE_SIZE > size_limit)
			return NULL;
		page = malloc(sizeof(*page));
		page->content_hash = hash;
		page->holder_count = 0;
		memcpy(page->content, content, MEMORY_PAGE_SIZE);
		page->next_in_bucket = buckets[hash % BUCKET_COUNT];
		buckets[hash % BUCKET_COUNT] = page;
		stored_size = stored_size + MEMORY_PAGE_SIZE;
	}
	page->holder_count = page->holder_count + 1;
	return page;
}

/* takes @page out of the chain of its bucket */
static void remove_from_bucket(struct stored_page *page)
{
	size_t bucket = page->content_hash % BUCKET_COUNT;
	struct stored_page *previous;

	if (buckets[bucket] == page) {
		buckets[bucket] = page->next_in_bucket;
		return;
	}

	/* find the page that comes just before it in the chain */
	previous = buckets[bucket];
	while (previous->next_in_bucket != page)
		previous = previous->next_in_bucket;
	previous->next_in_bucket = page->next_in_bucket;
}

/* store_drop - gives back one hold on @page; frees it if that was the last */
void store_drop(struct stored_page *page)
{
	page->holder_count = page->holder_count - 1;
	if (page->holder_count > 0)
		return;

	remove_from_bucket(page);
	free(page);
	stored_size = stored_size - MEMORY_PAGE_SIZE;
}

/* store_content - the bytes of a stored page */
const char *store_content(const struct stored_page *page)
{
	return page->content;
}

/* store_size - how many bytes the store holds now */
size_t store_size(void)
{
	return stored_size;
}

/* store_set_limit - sets the most bytes the store may hold; 0 for no limit */
void store_set_limit(size_t bytes)
{
	size_limit = bytes;
}
