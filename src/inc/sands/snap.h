/*
 * snap.h - snapshots of the box's memory, kept as a tree
 *
 * A snapshot stores only the pages that were written since its parent: the
 * snapshot the memory was last equal to. To learn what a page looked like at
 * a snapshot, look in the snapshot itself, then in its parent, and so on. A
 * page that none of them stores was still all zeroes.
 *
 * Taking a snapshot right after restoring an older one starts a new branch.
 *
 * A snapshot is kept for as long as something needs it: the caller who took
 * it, a snapshot that has it as parent, or the memory currently equal to it.
 * When nothing needs it any more, its pages are freed.
 *
 * A snapshot that only its single child still needs is folded into that
 * child: the child keeps the pages it lacked, and older versions of pages
 * the child stores itself are freed. This keeps chains short.
 *
 * The tree is in shared memory. The box and all its copies see the same
 * snapshots, and any of them can restore a snapshot that another one took.
 * Each process has its own current snapshot.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

struct snap;

/* call once, after shared_init() */
void snap_init(void);
/* call in a new copy of the box, right after the fork that made it */
void snap_copy_started(void);

/*
 * Takes a snapshot of the memory as it is now. Returns NULL, and changes
 * nothing, if the store has no room for it.
 */
struct snap *snap_take(void);
/* makes the memory what it was when @target was taken */
void snap_restore(struct snap *target);
/* says the caller no longer needs @snap and will not use it again */
void snap_release(struct snap *snap);

/*
 * Gives @snap the name @name. Any copy of the box can then find it by that
 * name. A name already in use moves to @snap. A tagged snapshot is kept.
 */
void snap_tag(const char *name, struct snap *snap);
/*
 * Returns the snapshot called @name, or NULL. The caller holds it as if it
 * had taken it, and gives it up with snap_release().
 */
struct snap *snap_find_tag(const char *name);

/*
 * A snapshot can be written down as one hash per page of the memory: the
 * hash of what that page held, or 0 if it was still all zeroes. That list
 * and the pages it names are all another machine needs to rebuild it.
 */

/* writes that list for @snap; @hashes has room for every page */
void snap_describe(struct snap *snap, uint64_t *hashes);
/*
 * Builds a snapshot from such a list. Every page it names must be in the
 * store already. Returns the snapshot, held for the caller; it has no
 * parent.
 */
struct snap *snap_rebuild(const uint64_t *hashes);

/* how many bytes of page content @snap stores itself, without its parents */
size_t snap_stored_size(const struct snap *snap);
/* how many bytes of page content all the snapshots still kept store */
size_t snap_total_stored_size(void);
