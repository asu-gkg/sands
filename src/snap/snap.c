/*
 * snap.c - snapshots of the box's memory, kept as a tree
 */

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <sands/memory.h>
#include <sands/shared.h>
#include <sands/snap.h>
#include <sands/store.h>

#include "index.h"

struct snap {
	struct snap	*parent;	/* the snapshot taken before this one */
	int		holder_count;	/* how many things still need it */
	size_t		page_count;	/* how many pages this one stores */
	size_t		*page_numbers;	/* which pages they are */
	struct stored_page **pages;	/* their contents, kept in the store */
	/* what every page held at this snapshot, for looking it up fast */
	struct index_node *index;
};

#define TAG_COUNT	32
#define TAG_NAME_SIZE	32

/* a name for a snapshot, which every copy of the box can look up */
struct tag {
	char		name[TAG_NAME_SIZE];
	struct snap	*snap;		/* NULL if this tag is not in use */
};

static struct tag *tags;	/* TAG_COUNT of them, in shared memory */
/* in shared memory: the last number given to a builder of an index */
static unsigned long *last_index_maker;

/* the snapshot the memory was last equal to; NULL before the first one */
static struct snap *current_snap;

/* gives the pages that @snap stores back to the store */
static void drop_pages(struct snap *snap)
{
	size_t i;

	for (i = 0; i < snap->page_count; i++)
		store_drop(snap->pages[i]);
}

/* records that one more thing needs @snap */
static void hold(struct snap *snap)
{
	if (snap != NULL)
		snap->holder_count = snap->holder_count + 1;
}

/* records that one thing stopped needing @snap; frees it if none is left */
static void unhold(struct snap *snap)
{
	struct snap *parent;

	while (snap != NULL) {
		snap->holder_count = snap->holder_count - 1;
		if (snap->holder_count > 0)
			return;

		/* nothing needs it: free it, so it stops needing its parent */
		parent = snap->parent;
		drop_pages(snap);
		index_drop(snap->index);
		shared_free(snap->page_numbers);
		shared_free(snap->pages);
		shared_free(snap);
		snap = parent;
	}
}

/* returns true if @snap itself stores page @page_number */
static bool stores_page(const struct snap *snap, size_t page_number)
{
	size_t i;

	for (i = 0; i < snap->page_count; i++) {
		if (snap->page_numbers[i] == page_number)
			return true;
	}
	return false;
}

/* gives @snap room to list @most_pages pages, keeping the ones it lists now */
static void grow_page_lists(struct snap *snap, size_t most_pages)
{
	size_t numbers_size = snap->page_count * sizeof(size_t);
	size_t pages_size = snap->page_count * sizeof(struct stored_page *);
	size_t *page_numbers = shared_alloc(most_pages * sizeof(size_t));
	struct stored_page **pages =
		shared_alloc(most_pages * sizeof(struct stored_page *));

	memcpy(page_numbers, snap->page_numbers, numbers_size);
	memcpy(pages, snap->pages, pages_size);
	shared_free(snap->page_numbers);
	shared_free(snap->pages);
	snap->page_numbers = page_numbers;
	snap->pages = pages;
}

/*
 * Folds the parent of @snap into @snap, and frees the parent. This is only
 * right when @snap is the one thing that still needs the parent.
 */
static void absorb_parent(struct snap *snap)
{
	struct snap *parent = snap->parent;
	size_t most_pages = snap->page_count + parent->page_count;
	size_t i;

	grow_page_lists(snap, most_pages);

	for (i = 0; i < parent->page_count; i++) {
		if (stores_page(snap, parent->page_numbers[i])) {
			/* @snap has a newer version: the old one can go */
			store_drop(parent->pages[i]);
			continue;
		}
		snap->page_numbers[snap->page_count] = parent->page_numbers[i];
		snap->pages[snap->page_count] = parent->pages[i];
		snap->page_count = snap->page_count + 1;
	}

	/* @snap takes over the parent's hold on the grandparent */
	snap->parent = parent->parent;
	shared_free(parent->page_numbers);
	shared_free(parent->pages);
	shared_free(parent);
}

/* shortens the chain from @snap upwards by folding away unneeded parents */
static void compact_chain(struct snap *snap)
{
	while (snap != NULL) {
		while (snap->parent != NULL && snap->parent->holder_count == 1)
			absorb_parent(snap);
		snap = snap->parent;
	}
}

/* makes @snap the snapshot that the memory is equal to */
static void set_current_snap(struct snap *snap)
{
	hold(snap);
	unhold(current_snap);
	current_snap = snap;
	compact_chain(current_snap);
}

/* returns the stored page @page_number had at @snap; NULL means zeroes */
static struct stored_page *find_stored(const struct snap *snap,
				       size_t page_number)
{
	if (snap == NULL)
		return NULL;
	return index_get(snap->index, page_number);
}

/* returns what page @page_number held at @snap; NULL means all zeroes */
static const char *find_page(const struct snap *snap, size_t page_number)
{
	struct stored_page *page = find_stored(snap, page_number);

	if (page == NULL)
		return NULL;
	return store_content(page);
}

/*
 * Room for a list of page numbers, for take() and snap_restore(). A page
 * can be on such a list twice, so there is room for each page twice. It
 * is made once and used again each time: making it afresh costs time.
 */
static size_t *page_list(void)
{
	static size_t *list;

	if (list == NULL)
		list = malloc(2 * memory_page_count() * sizeof(size_t));
	return list;
}

/* whether page @page_number holds now what it held at the current snapshot */
static bool is_unchanged(size_t page_number)
{
	static const char zeroes[MEMORY_PAGE_SIZE];
	const char *before = find_page(current_snap, page_number);

	if (before == NULL)
		before = zeroes;
	return memcmp(before, memory_page(page_number),
		      MEMORY_PAGE_SIZE) == 0;
}

/* room for one hash for each page, made once like page_list() */
static uint64_t *hash_list(void)
{
	static uint64_t *list;

	if (list == NULL)
		list = malloc(memory_page_count() * sizeof(uint64_t));
	return list;
}

/*
 * Lists the pages that differ from the current snapshot, with the hash of
 * what each holds now. A page that was written but holds what it held
 * before is left out. This is the long part of taking a snapshot, and it
 * needs no lock: it reads only this process's memory and its snapshot.
 */
static size_t list_changed_pages(size_t *page_numbers, uint64_t *hashes)
{
	size_t dirty_count = memory_list_dirty_pages(page_numbers);
	size_t changed_count = 0;
	size_t i;

	for (i = 0; i < dirty_count; i++) {
		if (is_unchanged(page_numbers[i]))
			continue;
		page_numbers[changed_count] = page_numbers[i];
		hashes[changed_count] =
			store_hash_content(memory_page(page_numbers[i]));
		changed_count = changed_count + 1;
	}
	return changed_count;
}

/*
 * Makes a snapshot that stores the @count pages listed, whose hashes are
 * @hashes; needs the lock.
 */
static struct snap *take(const size_t *changed_pages, const uint64_t *hashes,
			 size_t count)
{
	struct snap *snap = shared_alloc(sizeof(*snap));
	unsigned long maker = index_new_maker(last_index_maker);
	struct stored_page *stored;
	size_t i;

	snap->parent = current_snap;
	if (current_snap != NULL)
		snap->index = index_share(current_snap->index);
	hold(snap->parent);
	hold(snap);	/* for the caller, until snap_release() */
	snap->page_numbers = shared_alloc(count * sizeof(size_t));
	snap->pages = shared_alloc(count * sizeof(struct stored_page *));

	for (i = 0; i < count; i++) {
		stored = store_put_hashed(memory_page(changed_pages[i]),
					  hashes[i]);
		if (stored == NULL) {
			/* the store is full: undo; the memory stays as it was */
			unhold(snap);
			return NULL;
		}
		snap->page_numbers[i] = changed_pages[i];
		snap->pages[i] = stored;
		snap->page_count = snap->page_count + 1;
		index_set(&snap->index, changed_pages[i], stored, maker);
	}
	set_current_snap(snap);
	return snap;
}

/* snap_take - takes a snapshot of the memory as it is now */
struct snap *snap_take(void)
{
	size_t *changed_pages = page_list();
	uint64_t *hashes = hash_list();
	size_t count = list_changed_pages(changed_pages, hashes);
	struct snap *snap;

	shared_lock();
	snap = take(changed_pages, hashes, count);
	shared_unlock();

	/* the memory now equals this snapshot, with nothing written since */
	if (snap != NULL)
		memory_clear_listed();
	return snap;
}

/* snap_release - the caller no longer needs @snap */
void snap_release(struct snap *snap)
{
	shared_lock();
	unhold(snap);
	compact_chain(current_snap);
	shared_unlock();
}

/* called when this process exits: it is no longer at any snapshot */
static void leave_current_snap(void)
{
	shared_lock();
	set_current_snap(NULL);
	shared_unlock();
}

/* snap_init - call once, after shared_init() */
void snap_init(void)
{
	tags = shared_alloc(TAG_COUNT * sizeof(struct tag));
	last_index_maker = shared_alloc(sizeof(*last_index_maker));
	atexit(leave_current_snap);
}

/* returns the tag called @name, or NULL if there is none */
static struct tag *find_tag(const char *name)
{
	int i;

	for (i = 0; i < TAG_COUNT; i++) {
		if (tags[i].snap != NULL && strcmp(tags[i].name, name) == 0)
			return &tags[i];
	}
	return NULL;
}

/* returns a tag that is not in use; there must be one */
static struct tag *find_unused_tag(void)
{
	int i;

	for (i = 0; i < TAG_COUNT; i++) {
		if (tags[i].snap == NULL)
			return &tags[i];
	}
	abort();
}

/* snap_tag - gives @snap the name @name, taking it from any other snapshot */
void snap_tag(const char *name, struct snap *snap)
{
	struct tag *tag;

	shared_lock();
	tag = find_tag(name);
	if (tag == NULL)
		tag = find_unused_tag();

	/* the tag itself needs the snapshot, so it stays until re-tagged */
	hold(snap);
	unhold(tag->snap);
	tag->snap = snap;
	strncpy(tag->name, name, TAG_NAME_SIZE - 1);
	shared_unlock();
}

/* snap_find_tag - returns the snapshot called @name, held for the caller */
struct snap *snap_find_tag(const char *name)
{
	struct tag *tag;
	struct snap *snap = NULL;

	shared_lock();
	tag = find_tag(name);
	if (tag != NULL)
		snap = tag->snap;
	hold(snap);
	shared_unlock();
	return snap;
}

/* snap_copy_started - the copy is at the same snapshot as the original */
void snap_copy_started(void)
{
	shared_lock();
	hold(current_snap);
	shared_unlock();
}

/* snap_total_stored_size - bytes stored by all the snapshots still kept */
size_t snap_total_stored_size(void)
{
	return store_size();
}

/* snap_stored_size - how many bytes of page content @snap stores itself */
size_t snap_stored_size(const struct snap *snap)
{
	return snap->page_count * MEMORY_PAGE_SIZE;
}

/* puts page @page_number back to what it was at @snap */
static void restore_page(const struct snap *snap, size_t page_number)
{
	const char *content = find_page(snap, page_number);

	if (content == NULL)
		memset(memory_page(page_number), 0, MEMORY_PAGE_SIZE);
	else
		memcpy(memory_page(page_number), content, MEMORY_PAGE_SIZE);
}

/* the index of @snap; a box that has no snapshot yet is all zeroes */
static const struct index_node *index_of(const struct snap *snap)
{
	if (snap == NULL)
		return NULL;
	return snap->index;
}

/*
 * snap_restore - makes the memory what it was when @target was taken
 *
 * Only some pages can differ from @target: those written since the current
 * snapshot, and those that the current snapshot and @target hold
 * differently. The two indexes tell the latter without a search.
 *
 * The pages are copied without the lock, so that several processes can
 * check out at the same time. That is safe: the caller holds @target and
 * this process holds the current snapshot, so neither can be freed, and
 * the index and the pages of a finished snapshot never change.
 */
void snap_restore(struct snap *target)
{
	size_t *page_numbers = page_list();
	size_t count;
	size_t i;

	count = memory_list_dirty_pages(page_numbers);
	count = index_list_differences(index_of(current_snap),
				       index_of(target), page_numbers, count);
	for (i = 0; i < count; i++)
		restore_page(target, page_numbers[i]);

	/* the memory now equals @target, with nothing written since */
	shared_lock();
	set_current_snap(target);
	shared_unlock();
	memory_clear_written(page_numbers, count);
}

/* snap_describe - writes one hash per page of the memory as it was at @snap */
void snap_describe(struct snap *snap, uint64_t *hashes)
{
	size_t page_count = memory_page_count();
	struct stored_page *page;
	size_t page_number;

	shared_lock();
	for (page_number = 0; page_number < page_count; page_number++) {
		page = find_stored(snap, page_number);
		hashes[page_number] = 0;
		if (page != NULL)
			hashes[page_number] = store_hash_of(page);
	}
	shared_unlock();
}

/* snap_rebuild - builds a snapshot, without parent, from a list of hashes */
struct snap *snap_rebuild(const uint64_t *hashes)
{
	size_t page_count = memory_page_count();
	struct snap *snap;
	unsigned long maker;
	size_t page_number;

	shared_lock();
	maker = index_new_maker(last_index_maker);
	snap = shared_alloc(sizeof(*snap));
	hold(snap);	/* for the caller, until snap_release() */
	snap->page_numbers = shared_alloc(page_count * sizeof(size_t));
	snap->pages = shared_alloc(page_count * sizeof(struct stored_page *));

	for (page_number = 0; page_number < page_count; page_number++) {
		if (hashes[page_number] == 0)
			continue;	/* all zeroes: not stored at all */
		snap->page_numbers[snap->page_count] = page_number;
		snap->pages[snap->page_count] = store_find(hashes[page_number]);
		index_set(&snap->index, page_number,
			  snap->pages[snap->page_count], maker);
		snap->page_count = snap->page_count + 1;
	}
	shared_unlock();
	return snap;
}
