/*
 * box.h - a sandbox whose whole state can be committed and checked out
 */

#pragma once

struct snap;	/* a saved copy of the box: every thread and all the data */

void box_init(void);
void *box_mem(void);
void box_run(void);
struct snap *box_commit(void);
void box_checkout(const struct snap *snap);
