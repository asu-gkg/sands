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
