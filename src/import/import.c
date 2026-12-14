/*
 * import.c - copying files from the real machine into the box
 */

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <sands/fs.h>
#include <sands/import.h>

#define CHUNK_SIZE	(64 * 1024)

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
	close(host_file);
	if (number < 0)
		return number;
	return 0;
}

/* import_from_host - copies a host file into the box */
int import_from_host(const char *host_path, const char *box_path)
{
	struct stat description;

	if (stat(host_path, &description) != 0)
		return -errno;
	if (S_ISREG(description.st_mode))
		return import_file(host_path, box_path);
	return 0;	/* anything else is left out for now */
}
