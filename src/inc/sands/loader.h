/*
 * loader.h - puts an executable file from disk into memory
 *
 * An executable file says which of its parts must be in memory to run it
 * (its "segments": the code, the data), where each goes relative to the
 * others, and at which instruction the program starts.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* what the loader reports about a program it has put into memory */
struct loaded_program {
	void	*entry;			/* its first instruction */
	size_t	size;			/* how many bytes of memory it takes */
	/* the file's table of segments, which the program itself reads too */
	void	*segment_table;
	size_t	segment_count;
	size_t	segment_entry_size;
};

/*
 * Loads the executable at @path into the @room bytes at @where, which must
 * be all zeroes, and describes the result in @program. Returns false if the
 * file is missing, is not a program we can load, or does not fit.
 *
 * Only programs that can be placed at any address are accepted.
 */
bool loader_load(const char *path, void *where, size_t room,
		 struct loaded_program *program);
