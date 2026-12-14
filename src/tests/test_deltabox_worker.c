/*
 * test_deltabox_worker.c - the agent worker of the DeltaBox paper runs in
 * the box as it is, and goes back to an earlier point with a checkout
 *
 * The worker is a Python program that waits for orders on named pipes,
 * asks a language model what to do, and does it: looks at files, edits
 * them, runs git and shell commands. This program plays the two parts
 * that stay outside the box: the controller that gives the orders, and
 * the language model, whose answers are written down below.
 *
 * Needs /bin/bash, /usr/bin/git, the DeltaBox sources in refs/, and a
 * Python that can be placed at any address:
 *	SANDS_PYTHON=/path/to/bin/python3 build/test_deltabox_worker
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sands/box.h>
#include <sands/fs.h>
#include <sands/import.h>
#include <sands/pipe.h>

#define WORKER_SOURCES	"refs/delta-box-ae/worker"
#define LINE_SIZE	(64 * 1024)

/* the named pipes on which the worker takes orders and answers them */
#define ORDERS		"/tmp/agent.in"
#define ANSWERS		"/tmp/agent.out"
/* how the worker reaches the language model: it writes the name of its
 * request to one pipe, and reads from another that the answer is there */
#define MODEL_REQUESTS	"/tmp/npd_req.fifo"
#define MODEL_NOTICES	"/tmp/npd_notify.fifo"
#define MODEL_ANSWERS	"/tmp/npd_responses"

/* what the language model says in this test, one action for each step */
#define PREPARE	"{\"action\": \"Bash\", \"command\": \"git init -q . && " \
		"git add . && git -c user.name=a -c user.email=a@b " \
		"commit -q -m first && git log --oneline\"}"
#define LOOK	"{\"action\": \"ViewCode\", \"path\": \"calc.py\"}"
#define EDIT	"{\"action\": \"StringReplace\", \"path\": \"calc.py\", " \
		"\"old_str\": \"a - b\", \"new_str\": \"%s\"}"
#define RUN_TEST "{\"action\": \"Bash\", \"command\": \"%s test_calc.py\"}"

/* the pipe that programs in the box find under the name @path */
static int named_pipe(const char *path)
{
	return fs_pipe_of(fs_lookup(FS_TOP, path));
}

static void send_line(const char *pipe_path, const char *line)
{
	pipe_put(named_pipe(pipe_path), line, strlen(line));
	pipe_put(named_pipe(pipe_path), "\n", 1);
}

/* runs the box until a whole line has come out of the pipe at @pipe_path */
static void receive_line(const char *pipe_path, char *line)
{
	size_t length = 0;
	long count;

	for (;;) {
		count = pipe_take(named_pipe(pipe_path), line + length,
				  LINE_SIZE - 1 - length);
		if (count > 0)
			length = length + count;
		if (length > 0 && line[length - 1] == '\n')
			break;
		if (!box_run()) {
			puts("WRONG: the worker stopped");
			exit(1);
		}
	}
	line[length - 1] = '\0';
}

/* writes @text as JSON wants a string: in quotes, with \ before " and \ */
static void quote(const char *text, char *quoted)
{
	size_t length = 0;
	size_t i;

	quoted[length++] = '"';
	for (i = 0; text[i] != '\0'; i++) {
		if (text[i] == '"' || text[i] == '\\')
			quoted[length++] = '\\';
		quoted[length++] = text[i];
	}
	quoted[length++] = '"';
	quoted[length] = '\0';
}

/* plays the language model: answers the worker's next request with @action */
static void answer_as_model(const char *action)
{
	char request[200], path[300], quoted[2000], response[2200];
	int file;

	receive_line(MODEL_REQUESTS, request);	/* the name of the request */
	quote(action, quoted);
	snprintf(response, sizeof(response),
		 "{\"ok\": true, \"content\": %s}", quoted);
	snprintf(path, sizeof(path), MODEL_ANSWERS "/%s.json", request);
	file = fs_create_file(FS_TOP, path);
	fs_write_at(file, response, strlen(response), 0);
	send_line(MODEL_NOTICES, request);
}

/* prints the part of the worker's answer that says what it saw */
static void print_observation(const char *answer)
{
	const char *observation = strstr(answer, "\"observation\": ");
	const char *end = strstr(answer, ", \"finished\"");

	if (observation == NULL || end == NULL)
		printf("worker: %s\n\n", answer);
	else
		printf("worker: %.*s\n\n", (int)(end - observation),
		       observation);
}

/* one step of the agent: the worker asks the model, does @action, reports */
static void take_step(const char *action, char *answer)
{
	send_line(ORDERS, "{\"ctrl\": \"step\", \"ctrl_id\": \"step\"}");
	answer_as_model(action);
	receive_line(ANSWERS, answer);
	printf("model:  %s\n", action);
	print_observation(answer);
}

/* tries one way to fix the bug and runs the test; true if it passes now */
static bool try_fix(const char *new_text, const char *python, char *answer)
{
	char action[1200];

	snprintf(action, sizeof(action), EDIT, new_text);
	take_step(action, answer);
	if (strstr(answer, "\"step\": 3,") == NULL)
		puts("WRONG: the worker did not count this as step 3");
	snprintf(action, sizeof(action), RUN_TEST, python);
	take_step(action, answer);
	return strstr(answer, "test passed") != NULL;
}

/* copies in what the worker needs: programs, its own code, a repository */
static void fill_box(const char *python)
{
	import_python(python);
	import_program("/bin/bash");
	import_program("/usr/bin/git");
	import_program("/usr/bin/grep");
	fs_create_directory(FS_TOP, "/tmp");
	fs_create_directory(FS_TOP, "/app");
	import_from_host(WORKER_SOURCES, "/app/worker");
	import_from_host("src/guest_py/buggy_repo", "/repo");
}

/* starts the worker and runs it until it has made the pipe it answers on */
static bool start_worker(const char *python)
{
	const char *arguments[2] = { python, "/app/worker/agent_worker.py" };

	if (box_start_with(python, 2, arguments) < 0)
		return false;
	while (fs_lookup(FS_TOP, ANSWERS) < 0) {
		if (!box_run())
			return false;
	}
	return true;
}

int main(void)
{
	static char answer[LINE_SIZE];
	struct snap *before_the_fix;
	const char *python = getenv("SANDS_PYTHON");

	if (python == NULL || access(WORKER_SOURCES, R_OK) != 0) {
		puts("skipped: needs SANDS_PYTHON and " WORKER_SOURCES);
		return 0;
	}
	box_init();
	fill_box(python);
	if (!start_worker(python)) {
		puts("WRONG: the worker did not start");
		return 1;
	}
	send_line(ORDERS, "{\"ctrl\": \"init\", \"ctrl_id\": \"start\", "
		  "\"repo_path\": \"/repo\", \"task\": \"fix add()\"}");
	receive_line(ANSWERS, answer);
	printf("worker, on being told its task:\n  %.200s\n\n", answer);

	take_step(PREPARE, answer);
	take_step(LOOK, answer);
	before_the_fix = box_commit();
	puts("[committed the box; first try: multiply]\n");
	if (try_fix("a * b", python, answer))
		puts("WRONG: the test passed with a wrong fix");

	box_checkout(before_the_fix);
	puts("[checked the box out again; second try: add]\n");
	if (!try_fix("a + b", python, answer)) {
		puts("WRONG: the test did not pass with the right fix");
		return 1;
	}
	puts("ok: the second try, made from the same point, passed");
	return 0;
}
