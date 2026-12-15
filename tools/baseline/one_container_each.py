"""Runs the DeltaBox replay worker the usual way, for comparison with
serve_agents: one container (bubblewrap) for each agent, kept for the
agent's whole life, each with its own copy of the repository. Prints the
memory that each agent holds.

Usage:
    one_container_each.py PYTHON WORKER_DIRECTORY TASK_DIRECTORY AGENT_COUNT WORK_DIRECTORY

WORKER_DIRECTORY and TASK_DIRECTORY are as for serve_agents; the copies of
the repository and the pipes go to WORK_DIRECTORY, given as a full path.
"""
import json, os, shutil, subprocess, sys, time

python, worker_dir, task_dir, agent_count, work = sys.argv[1:6]
agent_count = int(agent_count)

def start(number):
    home = f"{work}/agent{number}"
    shutil.rmtree(home, ignore_errors=True)
    os.makedirs(f"{home}/tmp")
    shutil.copytree(f"{task_dir}/repo", f"{home}/testbed", symlinks=True)
    command = ["bwrap", "--ro-bind", "/usr", "/usr", "--ro-bind", "/lib", "/lib",
               "--ro-bind", "/lib64", "/lib64", "--ro-bind", "/bin", "/bin",
               "--ro-bind", "/etc", "/etc", "--ro-bind", "/srv", "/srv",
               "--bind", f"{home}/tmp", "/tmp", "--bind", f"{home}/testbed", "/testbed",
               "--ro-bind", worker_dir, "/app", "--proc", "/proc", "--dev", "/dev",
               "--unshare-pid", python, "/app/agent.py"]
    process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return home, process

def order(home, line):
    with open(f"{home}/tmp/agent.in", "w") as orders:
        orders.write(line + "\n")
    with open(f"{home}/tmp/agent.out") as answers:
        return answers.readline()

def tree(pid):
    found = [pid]
    for child in subprocess.run(["pgrep", "-P", str(pid)], capture_output=True, text=True).stdout.split():
        found += tree(int(child))
    return found

def memory_kb(pid, field):
    total = 0
    for member in tree(pid):
        try:
            for line in open(f"/proc/{member}/smaps_rollup"):
                if line.startswith(field + ":"):
                    total += int(line.split()[1])
        except OSError:
            pass
    return total

def report(label, agents):
    pss = [memory_kb(process.pid, "Pss") for home, process in agents]
    private = [memory_kb(process.pid, "Private_Dirty") + memory_kb(process.pid, "Private_Clean") for home, process in agents]
    print(f"{label}: for each agent {sum(pss)/len(pss)/1024:.0f} MB (its share of all memory), "
          f"{sum(private)/len(private)/1024:.0f} MB of it private")

agents = [start(number) for number in range(agent_count)]
for home, process in agents:
    while not os.path.exists(f"{home}/tmp/agent.out"):
        time.sleep(0.05)
    answer = order(home, json.dumps({"ctrl": "worker_index_build", "ctrl_id": "index", "root": "/testbed"}))
    assert '"ok": true' in answer, answer[:300]
report("after reading the sources", agents)

steps = [line.rstrip("\n").split(" ", 2) for line in open(f"{task_dir}/schedule.txt")]
step_ms = []
for kind, *rest in steps:
    if kind != "C":
        continue    # a container cannot go back; restores are left out
    for home, process in agents:
        begin = time.time()
        order(home, rest[1])
        step_ms.append((time.time() - begin) * 1000)
report("after the whole run", agents)
step_ms.sort()
print(f"a step took {step_ms[len(step_ms)//2]:.2f} ms in the middle case")
for home, process in agents:
    process.kill()
