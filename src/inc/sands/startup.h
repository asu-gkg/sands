/*
 * startup.h - what a program expects to find on its stack when it starts
 *
 * Linux hands a starting program a list of words at the top of its stack:
 * how many arguments it has and where they are, then a table of facts about
 * the program and the machine. A program built with the C library reads
 * this list before it does anything else.
 */

#pragma once

#include <stddef.h>

#include <sands/loader.h>

/* the list never needs more words than this */
#define STARTUP_MOST_WORDS	32
/* how many unpredictable bytes the program is given */
#define STARTUP_RANDOM_SIZE	16

/*
 * Writes the list for @program into @words and returns how many words it
 * has. The list holds the addresses of @name (the program's name, its only
 * argument) and of @random_bytes, so both must stay where they are, at a
 * place the program can read: inside the box.
 */
size_t startup_fill(unsigned long *words, const struct loaded_program *program,
		    const char *name, const void *random_bytes);
