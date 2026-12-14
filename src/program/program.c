/*
 * program.c - getting a program ready to run in a process
 */

#include <stdlib.h>
#include <string.h>
#include <sys/random.h>

#include <sands/fs.h>
#include <sands/loader.h>
#include <sands/memory.h>
#include <sands/process.h>
#include <sands/program.h>

/* room after the program for its arguments, variables and random bytes */
#define STRINGS_SIZE	(16 * MEMORY_PAGE_SIZE)

/* returns @size made larger, if need be, to fill whole pages */
static size_t in_whole_pages(size_t size)
{
	size_t page_count = size / MEMORY_PAGE_SIZE;

	if (size % MEMORY_PAGE_SIZE != 0)
		page_count = page_count + 1;
	return page_count * MEMORY_PAGE_SIZE;
}

/* a stretch of memory that strings are being copied into, one after another */
struct string_room {
	char	*next;
	char	*end;
};

/* copies @count strings into @room and notes in @placed where each went */
static int place_strings(struct string_room *room, int count,
			 const char *const *strings, const char **placed)
{
	size_t length;
	int i;

	for (i = 0; i < count && i < STARTUP_MOST_STRINGS; i++) {
		length = strlen(strings[i]) + 1;
		if (room->next + length > room->end)
			break;		/* no room for the rest */
		memcpy(room->next, strings[i], length);
		placed[i] = room->next;
		room->next = room->next + length;
	}
	return i;
}

/* fills the strings area at @area and notes in @facts where things went */
static void place_all(char *area, const struct program_strings *strings,
		      struct startup_facts *facts)
{
	char *random_bytes = area + STRINGS_SIZE - STARTUP_RANDOM_SIZE;
	struct string_room room = { .next = area, .end = random_bytes };

	facts->argument_count = place_strings(&room, strings->argument_count,
					      strings->arguments,
					      facts->arguments);
	facts->variable_count = place_strings(&room, strings->variable_count,
					      strings->variables,
					      facts->variables);
	if (getrandom(random_bytes, STARTUP_RANDOM_SIZE, 0) < 0)
		abort();
	facts->random_bytes = random_bytes;
}

/* loads the file at @path to @where; returns the bytes it takes, or -1 */
static long load_file(const char *path, int directory, char *where,
		      size_t room, struct loaded_program *program)
{
	int file_number = fs_lookup(directory, path);

	if (file_number < 0)
		return -1;
	if (!loader_load(file_number, where, room, program))
		return -1;
	return in_whole_pages(program->size);
}

/* program_load - loads an executable into a process's own space */
bool program_load(int process, int directory, const char *path,
		  const struct program_strings *strings,
		  struct program_start *start)
{
	struct loaded_program program, interpreter;
	struct startup_facts facts = { .program = &program };
	char *next = process_space(process);
	char *end = next + process_space_size();
	long size;

	if (fs_lookup(directory, path) < 0)
		return false;
	/* the loader needs zeroes where an earlier program may have been */
	process_clear_space(process);
	size = load_file(path, directory, next, end - next, &program);
	if (size < 0)
		return false;
	next = next + size;
	start->entry = program.entry;

	/* a program that names an interpreter is started in the interpreter */
	if (program.interpreter[0] != '\0') {
		size = load_file(program.interpreter, FS_TOP, next, end - next,
				 &interpreter);
		if (size < 0)
			return false;
		facts.interpreter_base = next;
		start->entry = interpreter.entry;
		next = next + size;
	}

	/* then the strings, and after them the heap */
	place_all(next, strings, &facts);
	next = next + STRINGS_SIZE;
	process_use_own_space(process, next);
	start->word_count = startup_fill(start->startup_words, &facts);
	return true;
}
