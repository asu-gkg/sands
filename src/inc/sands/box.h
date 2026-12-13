/*
 * box.h - a sandbox whose whole state can be committed and checked out
 */

#pragma once

struct snap;	/* a saved copy of the box: its registers and its memory */

void box_init(void (*guest)(void));
void *box_mem(void);
void box_run(void);
void box_yield(void);
struct snap *box_commit(void);
void box_checkout(const struct snap *snap);
