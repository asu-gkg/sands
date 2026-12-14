/*
 * dir.c - directories: files whose content is a list of names
 *
 * A directory's content is a row of entries, each a name with the number
 * of the file or directory of that name. An entry with number 0 is empty.
 */

#include <errno.h>
#include <string.h>

#include "internal.h"

struct dir_entry {
	int	number;			/* 0 if this entry is empty */
	char	name[FS_NAME_SIZE];
};

/* reads the entry at @position; returns false past the last entry */
static bool read_entry(int directory, size_t position, struct dir_entry *entry)
{
	size_t offset = position * sizeof(*entry);

	return inode_read(directory, entry, sizeof(*entry), offset) ==
	       sizeof(*entry);
}

static void write_entry(int directory, size_t position,
			const struct dir_entry *entry)
{
	size_t offset = position * sizeof(*entry);

	inode_write(directory, entry, sizeof(*entry), offset);
}

/*
 * Looks for the entry called @name. Returns its position, or -1; an empty
 * @name finds the first empty entry.
 */
static long find_entry(int directory, const char *name, struct dir_entry *entry)
{
	size_t position;

	for (position = 0; read_entry(directory, position, entry); position++) {
		if (name[0] == '\0' && entry->number == 0)
			return position;
		if (entry->number != 0 && strcmp(entry->name, name) == 0)
			return position;
	}
	return -1;
}

/* dir_find - returns the number of the entry called @name, or -ENOENT */
int dir_find(int directory, const char *name)
{
	struct dir_entry entry;

	if (find_entry(directory, name, &entry) < 0)
		return -ENOENT;		/* "no such file or directory" */
	return entry.number;
}

/* dir_add - adds an entry called @name for file @number */
int dir_add(int directory, const char *name, int number)
{
	struct dir_entry entry;
	long position = find_entry(directory, "", &entry);

	if (strlen(name) >= FS_NAME_SIZE)
		return -ENAMETOOLONG;
	/* no empty entry to reuse: add one at the end */
	if (position < 0)
		position = inode_get(directory)->size / sizeof(entry);

	memset(&entry, 0, sizeof(entry));
	entry.number = number;
	strcpy(entry.name, name);
	write_entry(directory, position, &entry);
	return 0;
}

/* dir_remove - empties the entry called @name */
int dir_remove(int directory, const char *name)
{
	struct dir_entry entry;
	long position = find_entry(directory, name, &entry);

	if (position < 0)
		return -ENOENT;
	memset(&entry, 0, sizeof(entry));
	write_entry(directory, position, &entry);
	return 0;
}

/*
 * dir_next - finds the first entry in use at or after *@position. Copies its
 * name to @name, moves *@position past it and returns its number; returns 0
 * when there are no more entries.
 */
int dir_next(int directory, size_t *position, char *name)
{
	struct dir_entry entry;

	while (read_entry(directory, *position, &entry)) {
		*position = *position + 1;
		if (entry.number == 0)
			continue;
		strcpy(name, entry.name);
		return entry.number;
	}
	return 0;
}

/* dir_name_of - copies to @name the name that file @number has in here */
bool dir_name_of(int directory, int number, char *name)
{
	struct dir_entry entry;
	size_t position = 0;

	while (read_entry(directory, position, &entry)) {
		if (entry.number == number) {
			strcpy(name, entry.name);
			return true;
		}
		position = position + 1;
	}
	return false;
}
