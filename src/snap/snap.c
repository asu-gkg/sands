/*
 * snap.c - snapshots of the box's memory, kept as a tree
 */

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <sands/memory.h>
#include <sands/snap.h>

struct snap {
	struct snap	*parent;	/* the snapshot taken before this one */
	int		holder_count;	/* how many things still need it */
	size_t		page_count;	/* how many pages this one stores */
	size_t		*page_numbers;	/* which pages they are */
	char		*page_contents;	/* their contents, one after another */
};

/* the snapshot the memory was last equal to; NULL before the first one */
static struct snap *current_snap;
/* the bytes of page content stored by all the snapshots not yet freed */
static size_t total_stored_size;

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
		total_stored_size = total_stored_size - snap_stored_size(snap);
		free(snap->page_numbers);
		free(snap->page_contents);
		free(snap);
		snap = parent;
	}
}

/* makes @snap the snapshot that the memory is equal to */
static void set_current_snap(struct snap *snap)
{
	hold(snap);
	unhold(current_snap);
	current_snap = snap;
}

/* returns where @snap keeps the content of the @index-th page it stores */
static char *stored_page(const struct snap *snap, size_t index)
{
	return snap->page_contents + index * MEMORY_PAGE_SIZE;
}

/* snap_take - stores the pages written since the current snapshot */
struct snap *snap_take(void)
{
	struct snap *snap = malloc(sizeof(*snap));
	size_t page_number;
	size_t i;

	snap->parent = current_snap;
	hold(snap->parent);
	snap->holder_count = 0;
	hold(snap);	/* for the caller, until snap_release() */
	snap->page_numbers = malloc(memory_page_count() * sizeof(size_t));
	snap->page_count = memory_list_dirty_pages(snap->page_numbers);
	snap->page_contents = malloc(snap->page_count * MEMORY_PAGE_SIZE);

	for (i = 0; i < snap->page_count; i++) {
		page_number = snap->page_numbers[i];
		memcpy(stored_page(snap, i), memory_page(page_number),
		       MEMORY_PAGE_SIZE);
	}

	total_stored_size = total_stored_size + snap_stored_size(snap);

	/* the memory now equals this snapshot, with nothing written since */
	set_current_snap(snap);
	memory_clear_dirty();
	return snap;
}

/* snap_release - the caller no longer needs @snap */
void snap_release(struct snap *snap)
{
	unhold(snap);
}

/* snap_total_stored_size - bytes stored by all the snapshots still kept */
size_t snap_total_stored_size(void)
{
	return total_stored_size;
}

/* snap_stored_size - how many bytes of page content @snap stores itself */
size_t snap_stored_size(const struct snap *snap)
{
	return snap->page_count * MEMORY_PAGE_SIZE;
}

/* returns what page @page_number held at @snap; NULL means all zeroes */
static const char *find_page(const struct snap *snap, size_t page_number)
{
	size_t i;

	/* look in the snapshot itself, then in its parent, and so on */
	while (snap != NULL) {
		for (i = 0; i < snap->page_count; i++) {
			if (snap->page_numbers[i] == page_number)
				return stored_page(snap, i);
		}
		snap = snap->parent;
	}
	return NULL;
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

/* returns true if @ancestor is @snap itself or one of its parents */
static bool is_ancestor(const struct snap *ancestor, const struct snap *snap)
{
	while (snap != NULL) {
		if (snap == ancestor)
			return true;
		snap = snap->parent;
	}
	return false;
}

/* returns the nearest snapshot that both @a and @b descend from, or NULL */
static const struct snap *shared_ancestor(const struct snap *a,
					  const struct snap *b)
{
	while (a != NULL && !is_ancestor(a, b))
		a = a->parent;
	return a;
}

/* marks every page stored by @snap and its parents, stopping before @stop */
static void mark_stored_pages(const struct snap *snap, const struct snap *stop,
			      bool *is_marked)
{
	size_t i;

	while (snap != stop) {
		for (i = 0; i < snap->page_count; i++)
			is_marked[snap->page_numbers[i]] = true;
		snap = snap->parent;
	}
}

/* marks every page written since the current snapshot was taken or restored */
static void mark_dirty_pages(bool *is_marked)
{
	size_t *page_numbers = malloc(memory_page_count() * sizeof(size_t));
	size_t dirty_count = memory_list_dirty_pages(page_numbers);
	size_t i;

	for (i = 0; i < dirty_count; i++)
		is_marked[page_numbers[i]] = true;
	free(page_numbers);
}

/*
 * snap_restore - makes the memory what it was when @target was taken
 *
 * Only some pages can differ from @target: those written since the current
 * snapshot, and those stored by snapshots on the way from the current one
 * up to the ancestor it shares with @target, and from there down to @target.
 */
void snap_restore(struct snap *target)
{
	const struct snap *shared = shared_ancestor(current_snap, target);
	size_t page_count = memory_page_count();
	bool *may_differ = calloc(page_count, sizeof(bool));
	size_t page_number;

	mark_dirty_pages(may_differ);
	mark_stored_pages(current_snap, shared, may_differ);
	mark_stored_pages(target, shared, may_differ);

	for (page_number = 0; page_number < page_count; page_number++) {
		if (may_differ[page_number])
			restore_page(target, page_number);
	}
	free(may_differ);

	/* the memory now equals @target, with nothing written since */
	set_current_snap(target);
	memory_clear_dirty();
}
