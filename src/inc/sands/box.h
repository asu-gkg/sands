/*
 * box.h - a sandbox whose whole state can be committed and checked out
 */

#pragma once

#include <stddef.h>

struct snap;	/* a saved copy of the box: every thread and all the data */

void box_init(void);
void *box_mem(void);
void box_run(void);
struct snap *box_commit(void);
void box_checkout(struct snap *snap);
/* says the caller no longer needs @snap; it is freed once nothing else does */
void box_release(struct snap *snap);

/* how many bytes the whole box is: what a full copy of it would take */
size_t box_size(void);
/* how many bytes @snap stores itself: the pages changed since its parent */
size_t box_snap_size(const struct snap *snap);
/* how many bytes all the snapshots not yet freed store together */
size_t box_stored_size(void);
