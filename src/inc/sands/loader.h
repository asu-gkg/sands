/*
 * loader.h - puts an executable file into memory, ready to run
 *
 * An executable file says which of its parts must be in memory to run it
 * (its "segments": the code, the data), where each goes relative to the
 * others, and at which instruction the program starts.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* room for the path of the program that a dynamic executable asks for */
#define LOADER_PATH_SIZE	128

/* what the loader reports about a program it has put into memory */
struct loaded_program {
	void	*entry;			/* its first instruction */
	size_t	size;			/* how many bytes of memory it takes */
	/* the file's table of segments, which the program itself reads too */
	void	*segment_table;
	size_t	segment_count;
	size_t	segment_entry_size;
	/*
	 * Most executables do not contain all their code. They name another
	 * program, their "interpreter" (on Linux the dynamic loader, ld.so),
	 * which must be started in their place: it then finds the libraries
	 * they need and puts everything together. Empty if they name none.
	 */
	char	interpreter[LOADER_PATH_SIZE];
};

/*
 * Loads the executable that is file @file_number of the box's file system
 * into the @room bytes at @where, which must be all zeroes, and describes
 * the result in @program. Returns false if the file is not a program we
 * can load, or does not fit.
 *
 * Only programs that can be placed at any address are accepted.
 */
bool loader_load(int file_number, void *where, size_t room,
		 struct loaded_program *program);
