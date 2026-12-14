/*
 * worker.h - the replay worker of the DeltaBox paper, run in the box
 *
 * The worker is a Python program from the DeltaBox sources. It waits for
 * orders on a named pipe, does what they say in a task's repository (looks
 * at files, searches, edits, runs tests), and answers on another pipe.
 * The experiments that replay the paper's recorded agent runs use it.
 */

#pragma once

#include <stdbool.h>

/* an answer of the worker is shorter than this many bytes */
#define WORKER_ANSWER_SIZE	(1024 * 1024)

/*
 * Copies into the box what every worker needs, whatever its task: the
 * Python at @python, the programs the worker starts, and the worker's own
 * code from @worker_directory (replay/guest of the DeltaBox sources).
 * Returns false if something could not be copied.
 */
bool worker_import(const char *python, const char *worker_directory);

/*
 * Copies the task's source tree at @repository into the box, starts the
 * worker and has it read the sources. Returns false if that fails. When
 * it returns true the worker is waiting for its first order.
 */
bool worker_start(const char *python, const char *repository);

/*
 * Sends the worker @order, a line of JSON, runs the box until the answer
 * has come, and stores it in the WORKER_ANSWER_SIZE bytes at @answer.
 * Returns true if the worker says it did what was ordered.
 */
bool worker_order(const char *order, char *answer);
