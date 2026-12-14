/*
 * channel.c - exchanging lines of text with a program in the box
 */

#include <string.h>

#include <sands/box.h>
#include <sands/channel.h>
#include <sands/fs.h>
#include <sands/pipe.h>

bool channel_exists(const char *pipe_path)
{
	int number = fs_lookup(FS_TOP, pipe_path);

	return number >= 0 && fs_kind_of(number) == FS_NAMED_PIPE;
}

/* the pipe that programs in the box find under the name @pipe_path */
static int pipe_at(const char *pipe_path)
{
	return fs_pipe_of(fs_lookup(FS_TOP, pipe_path));
}

void channel_send_line(const char *pipe_path, const char *line)
{
	pipe_put(pipe_at(pipe_path), line, strlen(line));
	pipe_put(pipe_at(pipe_path), "\n", 1);
}

bool channel_receive_line(const char *pipe_path, char *line, size_t size)
{
	size_t length = 0;
	long count;

	for (;;) {
		count = pipe_take(pipe_at(pipe_path), line + length,
				  size - 1 - length);
		if (count > 0)
			length = length + count;
		if (length > 0 && line[length - 1] == '\n')
			break;
		if (!box_run())
			return false;
	}
	line[length - 1] = '\0';
	return true;
}
