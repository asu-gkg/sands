/*
 * snap.c - snapshots of the box's memory, kept as a tree
 */

#include <stdlib.h>
#include <string.h>

#include <sands/memory.h>
#include <sands/snap.h>

struct snap {
	struct snap	*parent;	/* the snapshot taken before this one */
	size_t		page_count;	/* how many pages this one stores */
	size_t		*page_numbers;	/* which pages they are */
	char		*page_contents;	/* their contents, one after another */
};

/* the snapshot the memory was last equal to; NULL before the first one */
static struct snap *current_snap;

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
	snap->page_numbers = malloc(memory_page_count() * sizeof(size_t));
	snap->page_count = memory_list_dirty_pages(snap->page_numbers);
	snap->page_contents = malloc(snap->page_count * MEMORY_PAGE_SIZE);

	for (i = 0; i < snap->page_count; i++) {
		page_number = snap->page_numbers[i];
		memcpy(stored_page(snap, i), memory_page(page_number),
		       MEMORY_PAGE_SIZE);
	}

	/* the memory now equals this snapshot, with nothing written since */
	current_snap = snap;
	memory_clear_dirty();
	return snap;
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

/* snap_restore - makes the memory what it was when @target was taken */
void snap_restore(struct snap *target)
{
	size_t page_number;

	for (page_number = 0; page_number < memory_page_count(); page_number++)
		restore_page(target, page_number);

	/* the memory now equals @target, with nothing written since */
	current_snap = target;
	memory_clear_dirty();
}
