/*
 * program.h - getting a program ready to run in a process
 *
 * This puts together what the loader, the startup list and the process's
 * space each do: the executable is loaded into the space, its interpreter
 * after it if it names one, then its arguments and variables, and the heap
 * begins after those.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <sands/startup.h>

/* the arguments and the environment variables a program is started with */
struct program_strings {
	int		argument_count;
	const char	*arguments[STARTUP_MOST_STRINGS];
	int		variable_count;
	const char	*variables[STARTUP_MOST_STRINGS];
};

/* what a thread needs in order to begin the program */
struct program_start {
	void		*entry;		/* the first instruction to run */
	unsigned long	startup_words[STARTUP_MOST_WORDS];
	size_t		word_count;
};

/*
 * Loads the executable at @path, looked up from directory @directory, into
 * the own space of process @process, which from then on uses that space.
 * The strings are copied there, so they may be anywhere. Fills in @start.
 * Returns false if there is no such file or it cannot be loaded.
 */
bool program_load(int process, int directory, const char *path,
		  const struct program_strings *strings,
		  struct program_start *start);
