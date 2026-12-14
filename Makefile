# Makefile - builds every program in src/apps/ and src/tests/ into build/

CC	= gcc
CFLAGS	= -g -Og -Wall -Wextra -Isrc/inc

lib_src	 = $(wildcard src/box/*.c src/fs/*.c src/shell/*.c src/thread/*.c src/memory/*.c src/snap/*.c src/store/*.c)
lib_hdr	 = $(wildcard src/inc/sands/*.h)
programs = $(patsubst %.c,build/%,$(notdir $(wildcard src/apps/*.c src/tests/*.c)))

vpath %.c src/apps src/tests

all: $(programs)

# each program is one .c file linked with the library sources
build/%: %.c $(lib_src) $(lib_hdr)
	@mkdir -p build
	$(CC) $(CFLAGS) $< $(lib_src) -o $@

clean:
	rm -rf build

.PHONY: all clean
