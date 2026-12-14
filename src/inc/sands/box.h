/*
 * box.h - a sandbox whose whole state can be committed and checked out
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

struct snap;	/* a saved copy of the box: every thread and all the data */

void box_init(void);
void *box_mem(void);
/*
 * Copies the file at @host_path on the real machine, or the directory there
 * with everything in it, to @box_path in the box's file system. Returns 0,
 * or a negative error number.
 */
int box_import(const char *host_path, const char *box_path);
/*
 * Starts the executable file at @box_path in the box's file system: loads
 * it into the box's memory and starts a thread at its first instruction.
 * Its system calls are handled by the box. Returns the thread's id, or -1
 * if the file could not be loaded. The program takes the place of the data
 * that box_mem() returns.
 */
int box_start(const char *box_path);
/*
 * The same, with arguments for the program. By custom the first argument
 * is the program's own name.
 */
int box_start_with(const char *box_path, int argument_count,
		   const char *const *arguments);
/* imports the executable at @host_path as /program, then starts it */
int box_load(const char *host_path);
/*
 * Gives every thread one turn. Returns false if there was no thread left,
 * or if the box gave up.
 */
bool box_run(void);
/*
 * True if the last box_run() stopped because the guest needs something
 * that sands cannot do, and said so on the standard error output. So far
 * that is one thing: a fork child and its parent that must run at the
 * same time. A checkout of an earlier snapshot makes the box usable again.
 */
bool box_gave_up(void);
/* returns NULL, and changes nothing, if the storage limit does not allow it */
struct snap *box_commit(void);
void box_checkout(struct snap *snap);
/* says the caller no longer needs @snap; it is freed once nothing else does */
void box_release(struct snap *snap);

/*
 * Gives @snap the name @name. The box and all its copies can then find it
 * with box_find_tag(), also if another one of them took it. A tagged
 * snapshot is kept until the name is given to another snapshot.
 */
void box_tag(const char *name, struct snap *snap);
/* returns the snapshot called @name, or NULL; release it when done with it */
struct snap *box_find_tag(const char *name);

/*
 * A depot is a program on the network that keeps snapshots for boxes on any
 * machine (see depot.h for how to connect to one).
 *
 * box_push() uploads @snap under @name, sending only the pages the depot
 * lacks; it returns how many pages that was, or -1. box_pull() downloads the
 * snapshot called @name, fetching only the pages this machine lacks; it
 * returns the snapshot, ready for box_checkout(), or NULL.
 */
long box_push(int depot, const char *name, struct snap *snap);
struct snap *box_pull(int depot, const char *name);

/*
 * Splits the box in two. The operating system makes a copy of this whole
 * process, so afterwards there are two processes, each with its own box in
 * the same state. They run at the same time and no longer affect each other.
 * They do share the snapshots: each can check out what the other committed.
 * Returns 0 in the copy, and the copy's id in the original.
 */
int box_fork(void);
/* waits until the copy @copy_id has exited, and returns its exit code */
int box_wait(int copy_id);

/* how many bytes the whole box is: what a full copy of it would take */
size_t box_size(void);
/* how many bytes @snap stores itself: the pages changed since its parent */
size_t box_snap_size(const struct snap *snap);
/* how many bytes all the snapshots not yet freed store together */
size_t box_stored_size(void);
/*
 * how many bytes of memory the snapshots take in all: what they store, and
 * what is kept to find it again (the most this ever was, as memory given
 * back is kept for the next snapshots)
 */
size_t box_shared_size(void);
/* sets the most bytes the snapshots may store; 0, the default, is no limit */
void box_set_storage_limit(size_t bytes);
