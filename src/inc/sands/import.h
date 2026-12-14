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
