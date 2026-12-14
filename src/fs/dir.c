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
