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

/* returns a table entry that no file is using, or NULL if the table is full */
static struct file *find_unused_entry(struct filesystem *fs)
{
	int i;

	for (i = 0; i < FS_MAX_FILES; i++) {
		if (!fs->files[i].in_use)
			return &fs->files[i];
	}
	return NULL;
}

/* fs_write - creates the file @name, or replaces its text if it exists */
bool fs_write(struct filesystem *fs, const char *name, const char *text)
{
	struct file *file;

	if (strlen(name) >= FS_MAX_NAME_LENGTH)
		return false;
	if (strlen(text) >= FS_MAX_TEXT_LENGTH)
		return false;

	file = find_file(fs, name);
	if (file == NULL)
		file = find_unused_entry(fs);
	if (file == NULL)
		return false;

	file->in_use = true;
	strcpy(file->name, name);
	strcpy(file->text, text);
	return true;
}

/* fs_read - returns the text of the file @name, or NULL if there is none */
const char *fs_read(struct filesystem *fs, const char *name)
{
	struct file *file = find_file(fs, name);

	if (file == NULL)
		return NULL;
	return file->text;
}

/* fs_remove - deletes the file @name; returns false if there is none */
bool fs_remove(struct filesystem *fs, const char *name)
{
	struct file *file = find_file(fs, name);

	if (file == NULL)
		return false;
	file->in_use = false;
	return true;
}

/* fs_name_at - returns the name of the file in table entry @index, or NULL */
const char *fs_name_at(struct filesystem *fs, int index)
{
	if (!fs->files[index].in_use)
		return NULL;
	return fs->files[index].name;
}
