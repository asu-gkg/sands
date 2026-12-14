#!/usr/bin/env python3
"""Turns a recorded DeltaBox trace into a schedule for build/replay_deltabox.

The DeltaBox paper's data has, for each task, a file such as
psf__requests-863_p_eagle_mcts30_allstd_realrtt.jsonl: the checkpoints and
restores of one recorded agent run, in order, with the actions the worker
did before each checkpoint.

The schedule has one line for each of them:

    W <milliseconds the agent waited for the language model before a step>
    C <checkpoint id> <the order to send to the worker, as JSON>
    R <checkpoint id to go back to>

Usage: make_schedule.py TRACE.jsonl [REPOSITORY_PATH_IN_BOX] > schedule.txt
"""

import json
import sys


def order_for(event, repository):
    """The message that makes DeltaBox's replay worker do one step's actions."""
    return {
        "ctrl": "worker_exec",
        "ctrl_id": event["ckpt_id"],
        "ckpt_id": event["ckpt_id"],
        "ops": event.get("worker_ops") or [],
        "root": repository,
    }


def main():
    trace_path = sys.argv[1]
    repository = sys.argv[2] if len(sys.argv) > 2 else "/testbed"
    with open(trace_path) as trace:
        for line in trace:
            event = json.loads(line)
            if event["type"] == "ckpt":
                print("W", event.get("latency_ms", 0))
                order = json.dumps(order_for(event, repository))
                print("C", event["ckpt_id"], order)
            elif event["type"] == "restore":
                print("R", event["restore_to_ckpt_id"])


if __name__ == "__main__":
    main()
