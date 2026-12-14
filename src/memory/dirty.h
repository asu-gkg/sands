/*
 * dirty.h - for memory.c: starting to track which pages are written
 */

#pragma once

/* call once the block exists; all its pages then count as not written */
void dirty_start(void);
