/*
 * import.h - copying files from the real machine into the box
 *
 * The box's file system starts out empty. Programs and data that exist as
 * files on the real machine (the "host") are copied in before use. From
 * then on the box holds its own copy and never looks at the host's again,
 * so a snapshot of the box stays complete whatever happens outside.
 */

#pragma once

/*
 * Copies the file at @host_path, or the directory there with everything in
 * it, to @box_path in the box's file system. Directories on the way to
 * @box_path must exist. Returns 0, or a negative error number.
 */
int import_from_host(const char *host_path, const char *box_path);

/*
 * Copies the file or directory tree at @path to the same path in the box,
 * making the directories on the way to it first.
 */
int import_at_same_path(const char *path);
/*
 * Copies one of the machine's programs into the box, together with the
 * dynamic loader and the libraries it needs, all at their usual paths.
 * Which libraries those are is found out by asking the machine's "ldd".
 */
int import_program(const char *path);
/*
 * Copies the Python interpreter at @python into the box as import_program()
 * does, and with it the standard library that this Python uses.
 */
int import_python(const char *python);
