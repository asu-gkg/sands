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

/* the most arguments, and the most variables, a program can be given */
#define STARTUP_MOST_STRINGS	64
/* the list never needs more words than this */
#define STARTUP_MOST_WORDS	(2 * STARTUP_MOST_STRINGS + 32)
/* how many unpredictable bytes the program is given */
#define STARTUP_RANDOM_SIZE	16

/* what the list is made from */
struct startup_facts {
	const struct loaded_program	*program;
	/* where the program's interpreter was loaded; NULL if it has none */
	void				*interpreter_base;
	/* the program's arguments; the first is its own name */
	int				argument_count;
	const char			*arguments[STARTUP_MOST_STRINGS];
	/* its environment: settings of the form "NAME=value" */
	int				variable_count;
	const char			*variables[STARTUP_MOST_STRINGS];
	const void			*random_bytes;
};

/*
 * Writes the list into @words and returns how many words it has. The list
 * holds the addresses of the arguments and of the random bytes, so those
 * must stay where they are, at a place the program can read: inside the
 * box.
 */
size_t startup_fill(unsigned long *words, const struct startup_facts *facts);
