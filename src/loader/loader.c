/*
 * loader.c - puts an executable file into memory, ready to run
 *
 * Linux executables are in the ELF format: a header at the start of the
 * file, which points to a table with one entry for each segment.
 */

#include <elf.h>
#include <stdbool.h>
#include <string.h>

#include <sands/fs.h>
#include <sands/loader.h>

/* reads exactly @size bytes found @offset bytes into the file */
static bool read_at(int file, void *buffer, size_t size, size_t offset)
{
	return fs_read_at(file, buffer, size, offset) == (long)size;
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

/* notes the path of the interpreter that the executable asks for */
static bool read_interpreter(int file, const Elf64_Phdr *segment,
			     struct loaded_program *program)
{
	if (segment->p_filesz >= LOADER_PATH_SIZE)
		return false;
	return read_at(file, program->interpreter, segment->p_filesz,
		       segment->p_offset);
}

/*
 * Loads every segment that the header's table marks as needed in memory.
 * Notes in @program how far it reaches into the memory at @where, and
 * which interpreter it asks for.
 */
static bool load_segments(int file, const Elf64_Ehdr *header, void *where,
			  size_t room, struct loaded_program *program)
{
	Elf64_Phdr segment;
	size_t entry_offset;
	int i;

	for (i = 0; i < header->e_phnum; i++) {
		entry_offset = header->e_phoff + i * sizeof(segment);
		if (!read_at(file, &segment, sizeof(segment), entry_offset))
			return false;
		if (segment.p_type == PT_INTERP &&
		    !read_interpreter(file, &segment, program))
			return false;
		if (segment.p_type != PT_LOAD)
			continue;
		if (!load_segment(file, &segment, where, room))
			return false;
		if (segment.p_vaddr + segment.p_memsz > program->size)
			program->size = segment.p_vaddr + segment.p_memsz;
	}
	return true;
}

/* loader_load - loads the executable in file @file into memory at @where */
bool loader_load(int file, void *where, size_t room,
		 struct loaded_program *program)
{
	Elf64_Ehdr header;
	bool loaded;

	program->size = 0;
	program->interpreter[0] = '\0';
	loaded = read_at(file, &header, sizeof(header), 0) &&
		 can_load(&header) &&
		 load_segments(file, &header, where, room, program);
	if (!loaded)
		return false;

	program->entry = (char *)where + header.e_entry;
	/* the first segment holds the start of the file, table included */
	program->segment_table = (char *)where + header.e_phoff;
	program->segment_count = header.e_phnum;
	program->segment_entry_size = header.e_phentsize;
	return true;
}
