/*
 * store.c - where the contents of pages are kept
 *
 * Stored pages are found by a hash of their content: pages with the same
 * hash are chained together in one bucket.
 *
 * The store lives in shared memory, so every copy of the box uses the same
 * one. Its callers hold the shared lock.
 */

#include <stdint.h>
#include <string.h>

#include <sands/memory.h>
#include <sands/shared.h>
#include <sands/store.h>

/*
 * Stored pages are found by their hash in a table of this many buckets.
 * With far more buckets than pages, a bucket holds one page or none. The
 * table takes 8 MB of address space, and real memory only where used.
 */
#define BUCKET_COUNT	(1024 * 1024)

struct stored_page {
	struct stored_page	*next_in_bucket;
	uint64_t		content_hash;
	int			holder_count;
	char			content[MEMORY_PAGE_SIZE];
};

/* everything the store knows; one copy of it, in shared memory */
struct store_state {
	struct stored_page	*buckets[BUCKET_COUNT];
	size_t			stored_size;
	size_t			size_limit;	/* 0 means no limit */
};

static struct store_state *state;

/* store_init - sets up an empty store in shared memory */
void store_init(void)
{
	state = shared_alloc(sizeof(*state));
}

/*
 * Returns a number that is the same for equal contents. The page is taken
 * eight bytes at a time; each such word is mixed into the number so far
 * by a rotation and a multiplication, and a last step spreads the result
 * over all 64 bits. This is not a hash to guard against forgery.
 * It reads nothing of the store, so it needs no lock.
 */
uint64_t store_hash_content(const void *content)
{
	uint64_t hash = 14695981039346656037ULL;
	uint64_t word;
	size_t offset;

	for (offset = 0; offset < MEMORY_PAGE_SIZE; offset += sizeof(word)) {
		memcpy(&word, (const char *)content + offset, sizeof(word));
		hash = hash ^ word;
		hash = (hash << 29) | (hash >> 35);
		hash = hash * 1099511628211ULL;
	}
	hash = hash ^ (hash >> 32);
	hash = hash * 0x9E3779B97F4A7C15ULL;
	return hash ^ (hash >> 29);
}

/* returns the stored page whose bytes equal @content, or NULL */
static struct stored_page *find_stored_page(const void *content, uint64_t hash)
{
	struct stored_page *page = state->buckets[hash % BUCKET_COUNT];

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
	return store_put_hashed(content, store_hash_content(content));
}

/* store_put_hashed - the same, for a caller that already worked out @hash */
struct stored_page *store_put_hashed(const void *content, uint64_t hash)
{
	struct stored_page *page = find_stored_page(content, hash);

	if (page == NULL) {
		if (state->size_limit != 0 &&
		    state->stored_size + MEMORY_PAGE_SIZE > state->size_limit)
			return NULL;
		page = shared_alloc(sizeof(*page));
		page->content_hash = hash;
		page->holder_count = 0;
		memcpy(page->content, content, MEMORY_PAGE_SIZE);
		page->next_in_bucket = state->buckets[hash % BUCKET_COUNT];
		state->buckets[hash % BUCKET_COUNT] = page;
		state->stored_size = state->stored_size + MEMORY_PAGE_SIZE;
	}
	page->holder_count = page->holder_count + 1;
	return page;
}

/* takes @page out of the chain of its bucket */
static void remove_from_bucket(struct stored_page *page)
{
	size_t bucket = page->content_hash % BUCKET_COUNT;
	struct stored_page *previous;

	if (state->buckets[bucket] == page) {
		state->buckets[bucket] = page->next_in_bucket;
		return;
	}

	/* find the page that comes just before it in the chain */
	previous = state->buckets[bucket];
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
	shared_free(page);
	state->stored_size = state->stored_size - MEMORY_PAGE_SIZE;
}

/* store_content - the bytes of a stored page */
const char *store_content(const struct stored_page *page)
{
	return page->content;
}

/* store_size - how many bytes the store holds now */
size_t store_size(void)
{
	return state->stored_size;
}

/* store_set_limit - sets the most bytes the store may hold; 0 for no limit */
void store_set_limit(size_t bytes)
{
	state->size_limit = bytes;
}

/* store_hash_of - the hash of a stored page's bytes */
uint64_t store_hash_of(const struct stored_page *page)
{
	return page->content_hash;
}

/* store_find - the stored page with hash @hash, held once more; or NULL */
struct stored_page *store_find(uint64_t hash)
{
	struct stored_page *page = state->buckets[hash % BUCKET_COUNT];

	while (page != NULL && page->content_hash != hash)
		page = page->next_in_bucket;
	if (page != NULL)
		page->holder_count = page->holder_count + 1;
	return page;
}
