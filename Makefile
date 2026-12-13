# Makefile - builds every program in src/apps/ and src/tests/ into build/

CC	= gcc
CFLAGS	= -g -Og -Wall -Wextra -Isrc/inc

box_src	 = $(wildcard src/box/*.c)
box_hdr	 = $(wildcard src/inc/sands/*.h)
programs = $(patsubst %.c,build/%,$(notdir $(wildcard src/apps/*.c src/tests/*.c)))

vpath %.c src/apps src/tests

all: $(programs)

# each program is one .c file linked with the box sources
build/%: %.c $(box_src) $(box_hdr)
	@mkdir -p build
	$(CC) $(CFLAGS) $< $(box_src) -o $@

clean:
	rm -rf build

.PHONY: all clean
