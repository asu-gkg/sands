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
