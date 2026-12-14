/*
 * remote.c - sending snapshots to a depot, and fetching them from one
 *
 * In the depot a page is called "page-" plus its hash, and a snapshot's
 * list of hashes is called "snap-" plus the snapshot's name.
 */

#include <stdio.h>
#include <stdlib.h>

#include <sands/depot.h>
#include <sands/memory.h>
#include <sands/remote.h>
#include <sands/shared.h>
#include <sands/store.h>

static void page_name(uint64_t hash, char *name)
{
	snprintf(name, DEPOT_NAME_SIZE, "page-%016lx", hash);
}

static void list_name(const char *snapshot_name, char *name)
{
	snprintf(name, DEPOT_NAME_SIZE, "snap-%s", snapshot_name);
}

/* uploads the page with hash @hash unless the depot has it; true if sent */
static bool push_page(int depot, uint64_t hash)
{
	char name[DEPOT_NAME_SIZE];
	struct stored_page *page;

	page_name(hash, name);
	if (depot_has(depot, name))
		return false;

	shared_lock();
	page = store_find(hash);
	shared_unlock();
	depot_put(depot, name, store_content(page), MEMORY_PAGE_SIZE);
	shared_lock();
	store_drop(page);
	shared_unlock();
	return true;
}

/* remote_push - uploads @snap's list of pages and the pages the depot lacks */
long remote_push(int depot, const char *snapshot_name, struct snap *snap)
{
	size_t page_count = memory_page_count();
	uint64_t *hashes = malloc(page_count * sizeof(uint64_t));
	char name[DEPOT_NAME_SIZE];
	long sent_count = 0;
	size_t page_number;

	snap_describe(snap, hashes);
	for (page_number = 0; page_number < page_count; page_number++) {
		if (hashes[page_number] == 0)
			continue;	/* all zeroes: nothing to send */
		if (push_page(depot, hashes[page_number]))
			sent_count = sent_count + 1;
	}

	/* the list goes last, so that whoever sees it finds every page */
	list_name(snapshot_name, name);
	if (!depot_put(depot, name, hashes, page_count * sizeof(uint64_t)))
		sent_count = -1;
	free(hashes);
	return sent_count;
}

/*
 * Makes sure the page with hash @hash is in this machine's store, fetching
 * it from the depot if need be. Returns it, held once; sets *@was_fetched.
 */
static struct stored_page *pull_page(int depot, uint64_t hash,
				     bool *was_fetched)
{
	char content[MEMORY_PAGE_SIZE];
	char name[DEPOT_NAME_SIZE];
	struct stored_page *page;

	shared_lock();
	page = store_find(hash);
	shared_unlock();
	*was_fetched = (page == NULL);
	if (page != NULL)
		return page;

	page_name(hash, name);
	if (depot_get(depot, name, content, sizeof(content)) !=
	    MEMORY_PAGE_SIZE)
		return NULL;
	shared_lock();
	page = store_put(content);
	shared_unlock();
	return page;
}

/* gives back the holds taken while the pages were being gathered */
static void drop_pages(struct stored_page **pages, size_t page_count)
{
	size_t page_number;

	shared_lock();
	for (page_number = 0; page_number < page_count; page_number++) {
		if (pages[page_number] != NULL)
			store_drop(pages[page_number]);
	}
	shared_unlock();
}

/* remote_pull - downloads a snapshot, fetching only the pages we lack */
struct snap *remote_pull(int depot, const char *snapshot_name, long *fetched)
{
	size_t page_count = memory_page_count();
	size_t list_size = page_count * sizeof(uint64_t);
	uint64_t *hashes = malloc(list_size);
	struct stored_page **pages = calloc(page_count, sizeof(*pages));
	char name[DEPOT_NAME_SIZE];
	struct snap *snap = NULL;
	bool complete, was_fetched;
	size_t page_number;

	*fetched = 0;
	list_name(snapshot_name, name);
	complete = depot_get(depot, name, hashes, list_size) == (long)list_size;

	for (page_number = 0; complete && page_number < page_count;
	     page_number++) {
		if (hashes[page_number] == 0)
			continue;
		pages[page_number] = pull_page(depot, hashes[page_number],
					       &was_fetched);
		if (pages[page_number] == NULL)
			complete = false;
		else if (was_fetched)
			*fetched = *fetched + 1;
	}

	/* the snapshot takes its own hold on each page; ours can go */
	if (complete)
		snap = snap_rebuild(hashes);
	drop_pages(pages, page_count);
	free(pages);
	free(hashes);
	return snap;
}
