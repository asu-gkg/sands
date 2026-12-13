/*
 * fs.c - a tiny file system: a fixed table of named pieces of text
 */

#include <string.h>

#include <sands/fs.h>

/* returns the file called @name, or NULL if there is none */
static struct file *find_file(struct filesystem *fs, const char *name)
{
	struct file *file;
	int i;

	for (i = 0; i < FS_MAX_FILES; i++) {
		file = &fs->files[i];
		if (file->in_use && strcmp(file->name, name) == 0)
			return file;
	}
	return NULL;
}

/* fs_read - returns the text of the file @name, or NULL if there is none */
const char *fs_read(struct filesystem *fs, const char *name)
{
	struct file *file = find_file(fs, name);

	if (file == NULL)
		return NULL;
	return file->text;
}
