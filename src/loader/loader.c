/*
 * loader.c - puts an executable file from disk into memory
 *
 * Linux executables are in the ELF format: a header at the start of the
 * file, which points to a table with one entry for each segment.
 */

#include <elf.h>
#include <fcntl.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>

#include <sands/loader.h>

/* reads exactly @size bytes found @offset bytes into the file */
static bool read_at(int file, void *buffer, size_t size, off_t offset)
{
	return pread(file, buffer, size, offset) == (ssize_t)size;
}

/* returns true if @header describes a program we know how to load */
static bool can_load(const Elf64_Ehdr *header)
{
	if (memcmp(header->e_ident, ELFMAG, SELFMAG) != 0)
		return false;	/* not an ELF file at all */
	if (header->e_machine != EM_X86_64)
		return false;	/* built for another kind of processor */
	/* ET_DYN marks a program that can be placed at any address */
	return header->e_type == ET_DYN;
}

/* loader_load - loads the executable at @path into the memory at @where */
void *loader_load(const char *path, void *where, size_t room)
{
	Elf64_Ehdr header;
	int file = open(path, O_RDONLY);
	bool loaded;

	if (file < 0)
		return NULL;
	(void)room;	/* no segment is copied yet */
	loaded = read_at(file, &header, sizeof(header), 0) &&
		 can_load(&header);
	close(file);

	if (!loaded)
		return NULL;
	return (char *)where + header.e_entry;
}
