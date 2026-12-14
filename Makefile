# Makefile - builds every program in src/apps/ and src/tests/ into build/

CC	= gcc
# Our programs are linked in one piece and at fixed addresses, so that the
# same program has its code at the same addresses on every machine. A box
# holds such addresses (where a paused thread goes on), and a snapshot of
# it must stay valid when another machine reads it.
CFLAGS	= -g -Og -pthread -static -no-pie -Wall -Wextra -Isrc/inc

# every .c file under src/ except the programs themselves
all_src	 = $(wildcard src/*/*.c src/*/*.S)
not_lib	 = src/apps/% src/tests/% src/guest/% src/guest_libc/%
lib_src	 = $(filter-out $(not_lib), $(all_src))
lib_hdr	 = $(wildcard src/inc/sands/*.h)
programs = $(patsubst %.c,build/%,$(notdir $(wildcard src/apps/*.c src/tests/*.c)))

# programs for the box: separate executables, built without the C library
GUEST_CFLAGS = -O1 -nostdlib -static-pie -fPIE -ffreestanding \
	       -fno-stack-protector -Wall -Wextra
guests	 = $(patsubst src/guest/%.c,build/guest/%,$(wildcard src/guest/*.c))

vpath %.c src/apps src/tests

# ordinary C programs for the box: built with the C library, in one piece
LIBC_GUEST_CFLAGS = -O1 -static-pie -Wall -Wextra
libc_guests = $(patsubst src/guest_libc/%.c,build/guest/%,\
			 $(wildcard src/guest_libc/*.c))

all: $(programs) $(guests) $(libc_guests)

build/guest/%: src/guest_libc/%.c
	@mkdir -p build/guest
	$(CC) $(LIBC_GUEST_CFLAGS) $< -o $@

build/guest/%: src/guest/%.c src/guest/guest.h
	@mkdir -p build/guest
	$(CC) $(GUEST_CFLAGS) $< -o $@

# each program is one .c file linked with the library sources
build/%: %.c $(lib_src) $(lib_hdr)
	@mkdir -p build
	$(CC) $(CFLAGS) $< $(lib_src) -o $@

clean:
	rm -rf build

.PHONY: all clean
