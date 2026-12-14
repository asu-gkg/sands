/*
 * pipe_libc.c - an ordinary C program that uses a pipe and redirects its
 * own output into a file, the way a shell does for the commands it runs
 */

#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(void)
{
	char buffer[100];
	int ends[2];
	int file, terminal;
	long length;

	/* what goes into one end of a pipe comes out of the other */
	pipe(ends);
	write(ends[1], "through the pipe", 16);
	length = read(ends[0], buffer, sizeof(buffer));
	printf("  program: read \"%.*s\" from the pipe\n", (int)length, buffer);
	fflush(stdout);

	/* make descriptor 1, the standard output, stand for a file */
	file = open("/out.txt", O_WRONLY | O_CREAT, 0644);
	terminal = dup(1);
	dup2(file, 1);
	printf("this line went to the file\n");
	fflush(stdout);

	/* and put the terminal back */
	dup2(terminal, 1);
	close(file);
	file = open("/out.txt", O_RDONLY);
	length = read(file, buffer, sizeof(buffer));
	printf("  program: /out.txt holds \"%.*s\"\n", (int)length - 1, buffer);
	return 0;
}
