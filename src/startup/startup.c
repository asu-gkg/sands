/*
 * startup.c - what a program expects to find on its stack when it starts
 */

#include <elf.h>

#include <sands/memory.h>
#include <sands/startup.h>

/* a list being filled in */
struct word_list {
	unsigned long	*words;
	size_t		count;
};

static void add_word(struct word_list *list, unsigned long word)
{
	list->words[list->count] = word;
	list->count = list->count + 1;
}

/* a fact is two words: which fact it is (an AT_ number), and its value */
static void add_fact(struct word_list *list, unsigned long which,
		     unsigned long value)
{
	add_word(list, which);
	add_word(list, value);
}

/* startup_fill - writes the list a starting program reads from its stack */
size_t startup_fill(unsigned long *words, const struct loaded_program *program,
		    const char *name, const void *random_bytes)
{
	struct word_list list = { .words = words, .count = 0 };

	/* one argument, the name; then the environment, which is empty */
	add_word(&list, 1);
	add_word(&list, (unsigned long)name);
	add_word(&list, 0);		/* end of the arguments */
	add_word(&list, 0);		/* end of the environment */

	/* where the file's table of segments is, and what shape it has */
	add_fact(&list, AT_PHDR, (unsigned long)program->segment_table);
	add_fact(&list, AT_PHNUM, program->segment_count);
	add_fact(&list, AT_PHENT, program->segment_entry_size);
	add_fact(&list, AT_ENTRY, (unsigned long)program->entry);
	add_fact(&list, AT_PAGESZ, MEMORY_PAGE_SIZE);
	/* bytes the C library uses to protect itself against attacks */
	add_fact(&list, AT_RANDOM, (unsigned long)random_bytes);
	add_fact(&list, AT_EXECFN, (unsigned long)name);
	/* the program does not run with raised privileges */
	add_fact(&list, AT_SECURE, 0);
	add_fact(&list, AT_NULL, 0);		/* end of the facts */
	return list.count;
}
