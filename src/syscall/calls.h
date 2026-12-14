/*
 * calls.h - what each system call does for a program in the box
 */

#pragma once

#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <time.h>

#include <sands/process.h>
#include <sands/thread.h>

/*
 * Performs system call @number with its six @arguments on behalf of the
 * calling thread, and returns the result the program should see: zero or
 * more for success, a negative error number for failure.
 */
long calls_handle(long number, const long *arguments);

/*
 * Copies out the registers the program had at the call being handled, with
 * the instruction pointer just after its "syscall" instruction. In syscall.c.
 */
void calls_trapped_registers(struct thread_registers *registers);

/* the calls on files, in file_calls.c; each returns what the call returns */
long call_open(const char *path, int flags);
long call_close(int descriptor);
long call_read(int descriptor, void *buffer, size_t count);
long call_write(int descriptor, const void *buffer, size_t count);
long call_seek(int descriptor, long offset, int from);
long call_describe_open(int descriptor, struct stat *description);
long call_describe_path(const char *path, struct stat *description);
long call_delete(const char *path);
long call_make_directory(const char *path);
long call_change_directory(const char *path);
long call_current_directory(char *path, size_t size);
long call_make_pipe(int *descriptors, int flags);
long call_poll(struct pollfd *asked, long count, int timeout);
long call_read_at(int descriptor, void *buffer, size_t count, size_t offset);
long call_sleep_until(int clock, const struct timespec *wake_time);
long call_sleep_for(int clock, const struct timespec *duration);
long call_kill(int process, int signal);
/* @timeout is in milliseconds; negative means "wait for ever" */
long call_select(int descriptor_limit, fd_set *readable, fd_set *writable,
		 fd_set *in_trouble, int timeout);

/* pipe_calls.c: what a descriptor for a pipe does */
bool call_reads_pipe(const struct open_file *file);
bool call_writes_pipe(const struct open_file *file);
long call_read_pipe(struct open_file *file, void *buffer, size_t count);
long call_write_pipe(struct open_file *file, const void *buffer,
		     size_t count);
long call_make_named_pipe(const char *path, unsigned int mode);
void call_forget_named_pipe(int pipe);
long call_open_named_pipe(int number, int flags);

long call_check_path(const char *path);
long call_set_open_size(int descriptor, size_t size);
long call_set_size(const char *path, size_t size);
long call_set_mode(const char *path, unsigned int mode);
long call_duplicate(int descriptor, int wanted);
long call_duplicate_from(int descriptor, int lowest);
long call_rename(const char *old_path, const char *new_path);
long call_list_directory(int descriptor, char *buffer, size_t size);

/* the calls on processes, in process_calls.c */
long call_spawn_child(unsigned long child_stack, bool keeps_parent_memory);
long call_execute(const char *path, const char *const *arguments,
		  const char *const *variables);
long call_wait(int *status_out, int options);
