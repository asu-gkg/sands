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

/* copies one segment from the file to its place after @where */
static bool load_segment(int file, const Elf64_Phdr *segment, void *where,
			 size_t room)
{
	char *destination = (char *)where + segment->p_vaddr;

	if (segment->p_vaddr + segment->p_memsz > room)
		return false;
	/*
	 * Only p_filesz bytes are in the file. The rest of the segment, up
	 * to p_memsz, must be zeroes, which the memory already is.
	 */
	return read_at(file, destination, segment->p_filesz, segment->p_offset);
}

/*
 * Loads every segment that the header's table marks as needed in memory.
 * Sets @size to how far the program reaches into the memory at @where.
 */
static bool load_segments(int file, const Elf64_Ehdr *header, void *where,
			  size_t room, size_t *size)
{
	Elf64_Phdr segment;
	off_t entry_offset;
	int i;

	for (i = 0; i < header->e_phnum; i++) {
		entry_offset = header->e_phoff + i * sizeof(segment);
		if (!read_at(file, &segment, sizeof(segment), entry_offset))
			return false;
		if (segment.p_type != PT_LOAD)
			continue;
		if (!load_segment(file, &segment, where, room))
			return false;
		if (segment.p_vaddr + segment.p_memsz > *size)
			*size = segment.p_vaddr + segment.p_memsz;
	}
	return true;
}

/* loader_load - loads the executable at @path into the memory at @where */
bool loader_load(const char *path, void *where, size_t room,
		 struct loaded_program *program)
{
	Elf64_Ehdr header;
	int file = open(path, O_RDONLY);
	bool loaded;

	if (file < 0)
		return false;
	program->size = 0;
	loaded = read_at(file, &header, sizeof(header), 0) &&
		 can_load(&header) &&
		 load_segments(file, &header, where, room, &program->size);
	close(file);
	if (!loaded)
		return false;

	program->entry = (char *)where + header.e_entry;
	/* the first segment holds the start of the file, table included */
	program->segment_table = (char *)where + header.e_phoff;
	program->segment_count = header.e_phnum;
	program->segment_entry_size = header.e_phentsize;
	return true;
}
