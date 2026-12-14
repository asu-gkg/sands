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
