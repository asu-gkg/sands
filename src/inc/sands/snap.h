/*
 * snap.h - snapshots of the box's memory, kept as a tree
 *
 * A snapshot stores only the pages that were written since its parent: the
 * snapshot the memory was last equal to. To learn what a page looked like at
 * a snapshot, look in the snapshot itself, then in its parent, and so on. A
 * page that none of them stores was still all zeroes.
 *
 * Taking a snapshot right after restoring an older one starts a new branch.
 */

#pragma once

#include <stddef.h>

struct snap;

/* takes a snapshot of the memory as it is now */
struct snap *snap_take(void);
/* makes the memory what it was when @target was taken */
void snap_restore(struct snap *target);
/* how many bytes of page content @snap stores itself, without its parents */
size_t snap_stored_size(const struct snap *snap);
