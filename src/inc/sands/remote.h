/*
 * remote.h - sending snapshots to a depot, and fetching them from one
 *
 * This is how a box on one machine continues from a snapshot taken on
 * another. A snapshot travels as a list of page hashes; the pages travel
 * separately, each only once: a page that the other side already has is
 * not sent again.
 */

#pragma once

#include <sands/snap.h>

/*
 * Uploads @snap to the depot under @name: its list of pages, and every page
 * the depot does not have yet. Returns how many pages had to be uploaded,
 * or -1 if the depot could not be reached.
 */
long remote_push(int depot, const char *name, struct snap *snap);
/*
 * Downloads the snapshot called @name, fetching only the pages that this
 * machine's store lacks, and stores how many those were in *@fetched.
 * Returns the snapshot, held for the caller, or NULL if there is none.
 */
struct snap *remote_pull(int depot, const char *name, long *fetched);
