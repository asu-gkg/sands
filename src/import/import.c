/*
 * import.c - copying files from the real machine into the box
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <sands/fs.h>
#include <sands/import.h>

#define PATH_SIZE	1024
#define CHUNK_SIZE	(64 * 1024)

/* whether the owner of the open host file may run it as a program */
static bool host_file_is_executable(int host_file)
{
	struct stat description;

	if (fstat(host_file, &description) < 0)
		return false;
	return (description.st_mode & S_IXUSR) != 0;
}

/* copies the content of one host file into a new file in the box */
static int import_file(const char *host_path, const char *box_path)
{
	static char chunk[CHUNK_SIZE];
	int host_file = open(host_path, O_RDONLY);
	int number = fs_create_file(FS_TOP, box_path);
	size_t offset = 0;
	long length;

	if (host_file < 0)
		return -errno;
	while (number >= 0) {
		length = read(host_file, chunk, CHUNK_SIZE);
		if (length <= 0)
			break;
		if (fs_write_at(number, chunk, length, offset) != length)
			number = -ENOSPC;
		offset = offset + length;
	}
	if (number >= 0)
		fs_set_executable(number, host_file_is_executable(host_file));
	close(host_file);
	if (number < 0)
		return number;
	return 0;
}

/* copies a host directory, and everything in it, into the box */
static int import_directory(const char *host_path, const char *box_path)
{
	char host_entry[PATH_SIZE], box_entry[PATH_SIZE];
	DIR *directory = opendir(host_path);
	struct dirent *entry;
	int result = fs_create_directory(FS_TOP, box_path);

	if (directory == NULL)
		return -errno;
	if (result == -EEXIST)
		result = 0;	/* adding to an existing directory is fine */
	while (result >= 0 && (entry = readdir(directory)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0 ||
		    strcmp(entry->d_name, "..") == 0)
			continue;
		snprintf(host_entry, PATH_SIZE, "%s/%s", host_path,
			 entry->d_name);
		snprintf(box_entry, PATH_SIZE, "%s/%s", box_path,
			 entry->d_name);
		result = import_from_host(host_entry, box_entry);
	}
	closedir(directory);
	if (result < 0)
		return result;
	return 0;
}

/* import_from_host - copies a host file or directory tree into the box */
int import_from_host(const char *host_path, const char *box_path)
{
	struct stat description;

	if (stat(host_path, &description) != 0)
		return -errno;
	if (S_ISDIR(description.st_mode))
		return import_directory(host_path, box_path);
	if (S_ISREG(description.st_mode))
		return import_file(host_path, box_path);
	return 0;	/* anything else (devices, pipes) is left out */
}
