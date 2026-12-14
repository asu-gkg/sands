/*
 * maze.c - an agent gets a robot out of a maze by trying moves and rolling
 * the box back on dead ends. The robot itself cannot undo anything.
 */

#include <stdbool.h>
#include <stdio.h>

#include <sands/box.h>
#include <sands/thread.h>

static const char *maze[] = {
	"#########",
	"#S  #   #",
	"# # # # #",
	"# #   # #",
	"# #######",
	"#      E#",
	"#########",
};

/* everything the robot knows; it lives in the box's memory */
struct robot {
	char	next_move;	/* set by the agent: 'u', 'r', 'd' or 'l' */
	int	x, y;		/* where the robot is */
	int	step_count;	/* how many moves it has made */
	char	path[64];	/* the moves it has made */
};

/* pauses the robot and hands control to the agent, which picks the next move */
static char wait_for_next_move(struct robot *robot)
{
	thread_yield();
	return robot->next_move;
}

/* the guest: a robot that walks one square per move, unless it hits a wall */
static void robot_main(void)
{
	struct robot *robot = box_mem();
	int next_x, next_y;
	char move;

	robot->x = 1;
	robot->y = 1;
	for (;;) {
		move = wait_for_next_move(robot);
		next_x = robot->x;
		next_y = robot->y;
		if (move == 'u')
			next_y = next_y - 1;
		else if (move == 'd')
			next_y = next_y + 1;
		else if (move == 'l')
			next_x = next_x - 1;
		else if (move == 'r')
			next_x = next_x + 1;

		if (maze[next_y][next_x] == '#')
			continue;
		robot->x = next_x;
		robot->y = next_y;
		robot->path[robot->step_count++] = move;
	}
}

static const char directions[4] = { 'u', 'r', 'd', 'l' };
static bool visited[7][9];
static int rollback_count;
static int snapshot_count;
static size_t snapshot_bytes;
static size_t most_bytes_stored;

static bool robot_is_at_exit(struct robot *robot)
{
	return maze[robot->y][robot->x] == 'E';
}

/* tells the robot which way to go, then runs it until it has made the move */
static void make_move(struct robot *robot, char direction)
{
	robot->next_move = direction;
	box_run();
}

/*
 * The agent: looks for a way from the robot's current square to the exit.
 *
 * Returns true if it found one; the robot is then standing on the exit.
 * Returns false if there is none; the robot is then back on this square.
 */
static bool find_exit(struct robot *robot)
{
	struct snap *snap_at_this_square;
	int i;

	if (robot_is_at_exit(robot))
		return true;

	/* we have been on this square before, so it leads nowhere new */
	if (visited[robot->y][robot->x])
		return false;
	visited[robot->y][robot->x] = true;

	/* save the box so that we can come back to this square */
	snap_at_this_square = box_commit();
	snapshot_count = snapshot_count + 1;
	snapshot_bytes = snapshot_bytes + box_snap_size(snap_at_this_square);
	if (box_stored_size() > most_bytes_stored)
		most_bytes_stored = box_stored_size();

	for (i = 0; i < 4; i++) {
		make_move(robot, directions[i]);
		if (find_exit(robot))
			return true;

		/* that move led nowhere: undo it, then try the next one */
		box_checkout(snap_at_this_square);
		rollback_count++;
	}

	/* no move from this square works: we will never come back to it */
	box_release(snap_at_this_square);
	return false;
}

int main(void)
{
	struct robot *robot;

	box_init();
	thread_spawn(robot_main);
	robot = box_mem();
	box_run();
	if (find_exit(robot))
		printf("out in %d steps: %s (%d rollbacks)\n",
		       robot->step_count, robot->path, rollback_count);
	printf("%d snapshots: %zu KB if each were a full copy, %zu KB stored\n",
	       snapshot_count, snapshot_count * box_size() / 1024,
	       snapshot_bytes / 1024);
	printf("dead ends released: never more than %zu KB stored at once\n",
	       most_bytes_stored / 1024);
	return 0;
}
